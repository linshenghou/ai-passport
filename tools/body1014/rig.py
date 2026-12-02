"""Extract the original Body 1014 STEP geometry (CAD +Z up, front toward -Y)."""
from hashlib import sha256
from pathlib import Path

from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.IFSelect import IFSelect_RetDone
from OCP.Message import Message_ProgressRange
from OCP.Quantity import Quantity_Color
from OCP.RWGltf import RWGltf_CafWriter
from OCP.RWMesh import RWMesh_CoordinateSystem_Zup
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.TCollection import TCollection_AsciiString, TCollection_ExtendedString
from OCP.TDocStd import TDocStd_Document
from OCP.TopAbs import TopAbs_SHELL, TopAbs_SOLID
from OCP.TopExp import TopExp_Explorer
from OCP.XCAFDoc import XCAFDoc_ColorGen, XCAFDoc_ColorSurf, XCAFDoc_DocumentTool
from OCP.collections import IndexedDataMap_TCollection_AsciiString_TCollection_AsciiString, Sequence_TDF_Label

SOURCE_HASH = "2c678cf25f1ecb51281f50c00841e38e07024c39b071419abb1c1db693d18647"
# The export is a flattened product with unnamed B-reps. These indices are
# stable for the pinned STEP and OCCT version. All other solids form the base,
# column, chest and head. Left/right here are robot-relative.
SOLID_GROUPS = {
    "right_upper": (5, 14, 15, 16, 51, 99),
    "right_forearm": (4, 17, 59, 98),
    "right_hand": (*range(34, 50), 52, 96, 97),
    "left_upper": (61, 62, 63, 64, 65, 72, 101),
    "left_forearm": (71, 100),
    "left_hand": (*range(18, 34), 66),
}
# One forearm housing plus four hand details and one shoulder detail.
SHELL_GROUPS = ("left_forearm", "left_hand", "left_hand", "right_hand", "right_hand", "right_upper")
GROUPS = ("body", *SOLID_GROUPS)


def tessellate(source: Path, destination: Path):
    if sha256(source.read_bytes()).hexdigest() != SOURCE_HASH:
        raise ValueError("This rig requires the original Body 1014 STEP. A different model needs its own joint map.")
    reader = STEPCAFControl_Reader()
    original = TDocStd_Document(TCollection_ExtendedString("XCAF"))
    if reader.ReadFile(str(source)) != IFSelect_RetDone or not reader.Transfer(original):
        raise ValueError(f"Could not read {source}")
    shapes = XCAFDoc_DocumentTool.ShapeTool_s(original.Main())
    colors = XCAFDoc_DocumentTool.ColorTool_s(original.Main())
    roots = Sequence_TDF_Label()
    shapes.GetFreeShapes(roots)
    if roots.Length() != 1:
        raise ValueError("Unexpected STEP hierarchy")
    root = shapes.GetShape_s(roots.Value(1))
    if not BRepMesh_IncrementalMesh(root, 0.32, False, 0.3, True).IsDone():
        raise ValueError("STEP tessellation failed")
    groups = {name: TDocStd_Document(TCollection_ExtendedString("XCAF")) for name in GROUPS}
    solid_group = {index: name for name, indices in SOLID_GROUPS.items() for index in indices}
    for kind, expected in ((TopAbs_SOLID, 102), (TopAbs_SHELL, len(SHELL_GROUPS))):
        # Include free sheets exactly once. Shells inside solids were already
        # included by their owning solids; the wire and point datums stay out.
        parts = TopExp_Explorer(root, kind) if kind == TopAbs_SOLID else TopExp_Explorer(root, kind, TopAbs_SOLID)
        count = 0
        while parts.More():
            part = parts.Current()
            group = solid_group.get(count, "body") if kind == TopAbs_SOLID else SHELL_GROUPS[count]
            doc = groups[group]
            label = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main()).AddShape(part, False)
            color = Quantity_Color()
            if colors.GetColor(part, XCAFDoc_ColorSurf, color) or colors.GetColor(part, XCAFDoc_ColorGen, color):
                XCAFDoc_DocumentTool.ColorTool_s(doc.Main()).SetColor(label, color, XCAFDoc_ColorSurf)
            count += 1
            parts.Next()
        if count != expected:
            raise ValueError(f"Unexpected {kind} topology: expected {expected}, found {count}")

    for group, document in groups.items():
        XCAFDoc_DocumentTool.SetLengthUnit_s(document, .001)  # Source coordinates are millimetres.
        writer = RWGltf_CafWriter(TCollection_AsciiString(str(destination / f"{group}.glb")), True)
        # Intermediate groups and pivots share CAD axes; glTF converts mm to m.
        writer.ChangeCoordinateSystemConverter().SetOutputCoordinateSystem(RWMesh_CoordinateSystem_Zup)
        writer.SetMergeFaces(True)
        metadata = IndexedDataMap_TCollection_AsciiString_TCollection_AsciiString()
        if not writer.Perform(document, metadata, Message_ProgressRange()):
            raise ValueError(f"Failed to tessellate {group}")
