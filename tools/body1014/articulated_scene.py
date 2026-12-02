"""Draw the STEP chassis and the two articulated POKE v0.3.1 AIPOM arms."""
from hashlib import sha256
from math import cos, sin
from itertools import product
import xml.etree.ElementTree as ET

import numpy as np
from PIL import Image

from heart_effect import heart_light
from vtkmodules.util.numpy_support import vtk_to_numpy
from vtkmodules.vtkCommonMath import vtkMatrix4x4
from vtkmodules.vtkFiltersCore import vtkPolyDataNormals
from vtkmodules.vtkIOGeometry import vtkSTLReader
from vtkmodules.vtkIOImport import vtkGLTFImporter
from vtkmodules.vtkRenderingCore import (
    vtkActor, vtkLight, vtkPolyDataMapper, vtkRenderer, vtkRenderWindow,
    vtkWindowToImageFilter,
)
import vtkmodules.vtkRenderingOpenGL2  # Registers VTK's native rendering backend.


MODEL_NAME = "poke_v0_3_1_simplified"
MODEL_REVISION = "6c5338e3ad530884491a3e76c8324c8dc7121087"
URDF_SHA256 = "3c1b3e265e1d5a392040094f2f79f23dfc1178aa598f86352c239a45505c69a0"
MESH_SHA256 = "4c1d0753d71d75397ba010a26066b67c49095a45d023b11ce6189bd796f9d7c0"
HAND_LINKS = ("poke_aipom", "thumb_cmc_vl", "thumb_mcp_vl", "index_mcp_vl",
              "index_pp", "finger_mcp_vl", "finger_pp", "thumb_camera_link", "outer_camera_link")
# Surface points on the distal index and thumb meshes, in their URDF link
# frames (metres). The left and right fingertips have mirrored local X axes.
FINGERTIPS = {
    "R_index_pp": (.005195, -.047891, .001250, 1.),
    "L_index_pp": (-.005195, -.047891, .001250, 1.),
    "R_thumb_mcp_vl": (-.036372, .055177, .003154, 1.),
    "L_thumb_mcp_vl": (.036372, .055177, .003154, 1.),
}


def vector(text):
    return np.array([float(number) for number in text.split()])


def rotation(axis, angle):
    x, y, z = axis / np.linalg.norm(axis)
    cross = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + sin(angle) * cross + (1 - cos(angle)) * (cross @ cross)


def origin(element):
    matrix = np.eye(4)
    pose = element.find("origin")
    if pose is not None:
        roll, pitch, yaw = vector(pose.get("rpy", "0 0 0"))
        matrix[:3, :3] = (rotation(np.array([0, 0, 1]), yaw) @
                          rotation(np.array([0, 1, 0]), pitch) @
                          rotation(np.array([1, 0, 0]), roll))
        matrix[:3, 3] = vector(pose.get("xyz", "0 0 0"))
    return matrix


class Robot:
    """Traverse the URDF parent tree so every moving mesh follows its own link."""

    def __init__(self, directory):
        path = directory / f"{MODEL_NAME}.urdf"
        data = path.read_bytes()
        if sha256(data).hexdigest() != URDF_SHA256:
            raise ValueError(f"{path} must be the {MODEL_REVISION} AIPOM description")
        document = ET.fromstring(data)
        self.links = {link.get("name"): link for link in document.findall("link")}
        self.children = {}
        self.joints = set()
        child_links = set()
        for joint in document.findall("joint"):
            parent, child = joint.find("parent").get("link"), joint.find("child").get("link")
            axis = joint.find("axis")
            limit = joint.find("limit")
            bounds = (float(limit.get("lower")), float(limit.get("upper"))) if (
                limit is not None and "lower" in limit.attrib) else None
            name = joint.get("name")
            self.joints.add(name)
            child_links.add(child)
            self.children.setdefault(parent, []).append(
                (child, name, joint.get("type"), origin(joint),
                 vector(axis.get("xyz")) if axis is not None else np.array([1., 0., 0.]), bounds))
        self.root, = self.links.keys() - child_links

    def frames(self, coordinates, world):
        unknown = coordinates.keys() - self.joints
        if unknown:
            raise ValueError(f"Unknown URDF joints: {sorted(unknown)}")
        transforms = {self.root: world}
        pending = [self.root]
        while pending:
            parent = pending.pop()
            for child, name, kind, base, axis, bounds in self.children.get(parent, ()):
                value = coordinates.get(name, 0.)
                if not np.isfinite(value) or (bounds and not bounds[0] <= value <= bounds[1]):
                    raise ValueError(f"{name} outside its URDF limits: {value}")
                transform = transforms[parent] @ base
                if value:
                    motion = np.eye(4)
                    if kind in ("revolute", "continuous"):
                        motion[:3, :3] = rotation(axis, value)
                    elif kind == "prismatic":
                        motion[:3, 3] = axis * value
                    else:
                        raise ValueError(f"Unexpected movement of {name} ({kind})")
                    transform = transform @ motion
                transforms[child] = transform
                pending.append(child)
        return transforms


class Scene:
    """One orthographic camera, with the same materials in both clips."""

    def __init__(self, chassis, model_directory, world, width, height, supersample):
        self.world = np.asarray(world, dtype=float)
        self.width, self.height = width, height
        self.supersample = supersample
        self.robot = Robot(model_directory)
        self.renderer = vtkRenderer()
        self.renderer.SetBackground(8 / 255, 10 / 255, 13 / 255)
        self.window = vtkRenderWindow()
        self.window.SetOffScreenRendering(True)
        self.window.SetMultiSamples(0)
        self.window.SetSize(width * supersample, height * supersample)
        self.window.AddRenderer(self.renderer)

        importer = vtkGLTFImporter()
        importer.SetFileName(str(chassis))
        if not importer.Update():
            raise ValueError(f"Could not read STEP-derived chassis {chassis}")
        static_actors = list(importer.GetImportedActors())
        if not static_actors:
            raise ValueError("The STEP chassis has no visible surfaces")
        for actor in static_actors:
            material = actor.GetProperty()
            linear = np.array(material.GetColor())
            srgb = np.where(linear <= .0031308, linear * 12.92, 1.055 * linear ** (1 / 2.4) - .055)
            material.SetColor(*srgb)
            self._light_material(material)
            self.renderer.AddActor(actor)

        # Both optical modules are part of the hand. The optional PICO tracker
        # attached to each TCP is absent from the supplied STEP.
        self.actors = []
        self.hand_bounds = []
        mappers = {}
        checksums = {}
        for side in ("R", "L"):
            links = [f"j{i}_{side.lower()}{i}_urdf_asm" for i in range(1, 8)]
            links.extend(f"{side}_{part}" for part in HAND_LINKS)
            for link in links:
                for visual in self.robot.links[link].findall("visual"):
                    mesh = visual.find("geometry/mesh")
                    filename = mesh.get("filename")
                    if filename not in mappers:
                        path = model_directory / filename
                        checksums[filename] = sha256(path.read_bytes()).digest()
                        reader = vtkSTLReader()
                        reader.SetFileName(str(path))
                        reader.Update()
                        if not reader.GetOutput().GetNumberOfPolys():
                            raise ValueError(f"Empty URDF visual {path}")
                        normals = vtkPolyDataNormals()
                        normals.SetInputData(reader.GetOutput())
                        normals.SetFeatureAngle(40)
                        normals.Update()
                        mapper = vtkPolyDataMapper()
                        mapper.SetInputData(normals.GetOutput())
                        mapper.ScalarVisibilityOff()
                        mappers[filename] = mapper
                    actor = vtkActor()
                    actor.SetMapper(mappers[filename])
                    color = vector(visual.find("material/color").get("rgba"))
                    actor.GetProperty().SetColor(*color[:3])
                    self._light_material(actor.GetProperty())
                    self.renderer.AddActor(actor)
                    scale = vector(mesh.get("scale", "1 1 1"))
                    local = origin(visual) @ np.diag([*scale, 1.])
                    self.actors.append((actor, link, local))
                    if link.startswith(f"{side}_") or link.startswith("j7_"):
                        bounds = np.array(mappers[filename].GetBounds()).reshape(3, 2)
                        corners = np.array([(*xyz, 1.) for xyz in product(*bounds)]).T
                        self.hand_bounds.append((link, local @ corners))
        inventory = sha256()
        for filename, digest in sorted(checksums.items()):
            inventory.update(filename.encode() + b"\0" + digest)
        if inventory.hexdigest() != MESH_SHA256:
            raise ValueError(f"URDF visuals differ from the pinned {MODEL_REVISION} snapshot")

        self.renderer.AutomaticLightCreationOff()
        self.renderer.RemoveAllLights()
        for direction, power in [((-.75, 1.1, 1.25), .98), ((.9, .1, .85), .49), ((.1, 1.05, -.75), .4)]:
            light = vtkLight()
            light.SetLightTypeToCameraLight()
            light.SetPosition(*direction)
            light.SetFocalPoint(0, 0, 0)
            light.SetIntensity(power)
            self.renderer.AddLight(light)
        self.camera = self.renderer.GetActiveCamera()
        self.camera.ParallelProjectionOn()
        self.camera.SetViewUp(0, 0, 1)
        self.capture = vtkWindowToImageFilter()
        self.capture.SetInput(self.window)
        self.capture.SetInputBufferTypeToRGB()
        self.capture.ReadFrontBufferOff()
        self.capture.ShouldRerenderOff()

    @staticmethod
    def _light_material(material):
        material.SetInterpolationToPhong()
        material.SetAmbient(.19)
        material.SetDiffuse(.82)
        material.SetSpecular(.15)
        material.SetSpecularPower(30)

    def render(self, coordinates, yaw, elevation, center, half_height, *, check_hands=False, heart_strength=0., heart_beat=0.):
        frames = self.robot.frames(coordinates, self.world)
        for actor, link, visual in self.actors:
            transform = vtkMatrix4x4()
            transform.DeepCopy((frames[link] @ visual).ravel())
            actor.SetUserMatrix(transform)
        theta, pitch = np.deg2rad([yaw, elevation])
        direction = np.array([sin(theta), -cos(theta), np.tan(pitch)])
        if check_hands:
            # This portrait close-up intentionally cuts the elbows. Protect
            # both wrist flanges, digits and optical modules from the crop.
            right = np.array([cos(theta), sin(theta), 0.])
            up = np.cross(direction / np.linalg.norm(direction), right)
            scale = self.height / (2 * half_height)
            for link, corners in self.hand_bounds:
                relative = (frames[link] @ corners)[:3] - np.asarray(center)[:, None]
                if (abs(right @ relative).max() * scale > self.width / 2 - 4 or
                        abs(up @ relative).max() * scale > self.height / 2 - 4):
                    raise ValueError(f"Close-up crops {link} at the edge of the display")
        self.camera.SetFocalPoint(*center)
        self.camera.SetPosition(*(np.asarray(center) + 3 * direction))
        self.camera.SetParallelScale(half_height)
        self.renderer.ResetCameraClippingRange()
        self.window.Render()
        self.capture.Modified()
        self.capture.Update()
        rgb = vtk_to_numpy(self.capture.GetOutput().GetPointData().GetScalars())
        image = rgb.reshape(self.height * self.supersample, self.width * self.supersample, 3)[::-1]
        image = Image.fromarray(image)
        if heart_strength:
            tips = {}
            for link, local in FINGERTIPS.items():
                self.renderer.SetWorldPoint(*(frames[link] @ local))
                self.renderer.WorldToDisplay()
                x, y, _ = self.renderer.GetDisplayPoint()
                tips[link] = (x, image.height - 1 - y)
            image = heart_light(image, [tips["R_index_pp"], tips["L_index_pp"]],
                               [tips["R_thumb_mcp_vl"], tips["L_thumb_mcp_vl"]],
                               heart_strength, self.supersample, heart_beat)
        return image.resize((self.width, self.height), Image.Resampling.BOX)

    def close(self):
        self.window.Finalize()
