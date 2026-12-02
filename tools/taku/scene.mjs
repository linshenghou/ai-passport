import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { DRACOLoader } from 'three/addons/loaders/DRACOLoader.js';
import { mergeVertices } from 'three/addons/utils/BufferGeometryUtils.js';
import { DecalGeometry } from 'three/addons/geometries/DecalGeometry.js';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';

const WIDTH = 160, HEIGHT = 216, FRAMES = 72, SCALE = 3;
const BACKGROUND = '#080a0d';
const renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true });
renderer.setSize(WIDTH * SCALE, HEIGHT * SCALE);
renderer.setClearColor(BACKGROUND, 1);
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 0.95;
document.body.append(renderer.domElement);
const scene = new THREE.Scene();
// Soft studio reflections keep the official metallic wrist material visibly silver.
const environment = new RoomEnvironment();
const pmrem = new THREE.PMREMGenerator(renderer);
scene.environment = pmrem.fromScene(environment, 0.04).texture;
scene.environmentIntensity = 0.35;
environment.dispose();
pmrem.dispose();
scene.add(new THREE.HemisphereLight('#edf5ff', '#151c24', 0.95));
for (const [color, power, position] of [
  ['#ffffff', 2.6, [3, 4, -3]],
  ['#c9e2ff', 0.8, [2, 1, 3]],
  ['#b9d9ff', 1.8, [-3, 2, 1]],
]) {
  const light = new THREE.DirectionalLight(color, power);
  light.position.set(...position);
  scene.add(light);
}

function assemble(source, kinematics, nominal) {
  const meshes = new Map(), links = new Map(), joints = new Map();
  source.traverse(mesh => {
    if (!mesh.isMesh) return;
    const link = mesh.name.split('__')[0];
    if (!meshes.has(link)) meshes.set(link, []);
    meshes.get(link).push(mesh);
  });
  function link(name) {
    if (!links.has(name)) {
      const group = new THREE.Group();
      group.name = name;
      for (const mesh of meshes.get(name) ?? []) group.add(mesh.clone());
      links.set(name, group);
    }
    return links.get(name);
  }
  // Match Dyna's viewer: URDF fixed origin uses ZYX Euler order, then joint motion.
  for (const joint of kinematics.joints) {
    const origin = new THREE.Group(), motion = new THREE.Group();
    origin.position.fromArray(joint.xyz);
    origin.rotation.set(...joint.rpy, 'ZYX');
    origin.add(motion);
    motion.add(link(joint.child));
    link(joint.parent).add(origin);
    joints.set(joint.name, { motion, axis: new THREE.Vector3().fromArray(joint.axis).normalize(), type: joint.type });
  }
  for (const [name, value] of Object.entries(nominal)) {
    const joint = joints.get(name);
    if (!joint) throw new Error(`Unknown nominal joint ${name}`);
    if (joint.type === 'prismatic') joint.motion.position.copy(joint.axis).multiplyScalar(value);
    else joint.motion.quaternion.setFromAxisAngle(joint.axis, value);
  }
  const zUp = new THREE.Group();
  zUp.rotation.x = -Math.PI / 2;
  zUp.add(link(kinematics.root));
  const pivot = new THREE.Group();
  pivot.add(zUp);
  pivot.updateMatrixWorld(true);
  const center = new THREE.Box3().setFromObject(pivot).getCenter(new THREE.Vector3());
  zUp.position.sub(center);
  pivot.updateMatrixWorld(true);
  return pivot;
}

const loader = new GLTFLoader();
const draco = new DRACOLoader();
draco.setDecoderPath('/tools/taku/node_modules/three/examples/jsm/libs/draco/');
draco.setDecoderConfig({ type: 'js' });
loader.setDRACOLoader(draco);

try {
  const [model, kinematics, trajectory] = await Promise.all([
    loader.loadAsync('/assets/models/taku/body.glb'),
    fetch('/assets/models/taku/kinematics.json').then(r => r.json()),
    fetch('/assets/models/taku/trajectory.json').then(r => r.json()),
  ]);
  const robot = assemble(model.scene, kinematics, trajectory.nominal);
  // Use the published Dyna viewer material groups, with white face / dark eyes / black neck
  // from its official we-ingredients-taku-render.png portrait. GLB colors are URDF placeholders.
  const materials = {
    shell: new THREE.MeshPhysicalMaterial({ color: '#f2f3f2', roughness: 0.3, metalness: 0, clearcoat: 0.55, clearcoatRoughness: 0.3 }),
    head: new THREE.MeshPhysicalMaterial({ color: '#f2f3f2', roughness: 0.45, metalness: 0, clearcoat: 0.2, clearcoatRoughness: 0.3 }),
    band: new THREE.MeshPhysicalMaterial({ color: '#97999a', roughness: 0.5, metalness: 0, clearcoat: 0.15, clearcoatRoughness: 0.4 }),
    joint: new THREE.MeshPhysicalMaterial({ color: '#b7b9ba', roughness: 0.35, metalness: 0.3, clearcoat: 0, clearcoatRoughness: 0.25 }),
    chrome: new THREE.MeshPhysicalMaterial({ color: '#d3d6d8', roughness: 0.2, metalness: 0.95, clearcoat: 0, clearcoatRoughness: 0.25 }),
    black: new THREE.MeshPhysicalMaterial({ color: '#17181a', roughness: 0.38, metalness: 0, clearcoat: 0.25, clearcoatRoughness: 0.25 }),
    pad: new THREE.MeshPhysicalMaterial({ color: '#3e3e3e', roughness: 0.45, metalness: 0.15, clearcoat: 0.2, clearcoatRoughness: 0.35 }),
  };
  const contourMaterial = new THREE.LineBasicMaterial({ color: '#9bb1c6', transparent: true, opacity: 0.2, depthWrite: false });
  const renderedMeshes = [];
  robot.traverse(mesh => { if (mesh.isMesh) renderedMeshes.push(mesh); });
  for (const mesh of renderedMeshes) {
    const name = mesh.name.split('__')[0];
    const geometry = mesh.geometry.clone();
    geometry.deleteAttribute('normal');
    mesh.geometry = mergeVertices(geometry, 1e-4);
    mesh.geometry.computeVertexNormals();
    mesh.material = /gripper/.test(name) ? materials.pad : /wheel_rotate/.test(name) ? materials.black :
      /wheel_steering/.test(name) ? materials.joint : /^head_roll_link/.test(name) ? materials.head :
      /^head_/.test(name) ? materials.black : /torso_waist_pitch|shoulder_pitch/.test(name) ? materials.band :
      /wrist_pitch/.test(name) ? materials.chrome : materials.shell;
    const edges = new THREE.LineSegments(new THREE.EdgesGeometry(mesh.geometry, 38), contourMaterial);
    mesh.add(edges);
  }
  scene.add(robot);
  robot.updateMatrixWorld(true);
  // The official viewer adds its two rounded eyes as a projected decal, outside the GLB.
  // Keep the viewer's shape/placement and the official portrait's nearly black eye color.
  const headMeshes = renderedMeshes.filter(mesh => mesh.name.split('__')[0] === 'head_roll_link');
  if (!headMeshes.length) throw new Error('Taku head geometry is missing');
  const headBounds = new THREE.Box3();
  for (const mesh of headMeshes) headBounds.expandByObject(mesh);
  const headCenter = headBounds.getCenter(new THREE.Vector3()), headSize = headBounds.getSize(new THREE.Vector3());
  const eyeCenter = new THREE.Vector3(headCenter.x, headBounds.min.y + headSize.y * 0.56, headCenter.z);
  const hit = new THREE.Raycaster(eyeCenter.clone().add(new THREE.Vector3(1.5, 0, 0)), new THREE.Vector3(-1, 0, 0)).intersectObjects(headMeshes, false)[0];
  if (!hit) throw new Error('Cannot project Taku eyes onto its front face');
  const eyeCanvas = document.createElement('canvas');
  eyeCanvas.width = 512; eyeCanvas.height = 256;
  const eyeCtx = eyeCanvas.getContext('2d');
  eyeCtx.fillStyle = '#101416';
  for (const offset of [-92, 92]) {
    eyeCtx.beginPath(); eyeCtx.roundRect(256 + offset - 47, 36, 94, 184, 47); eyeCtx.fill();
  }
  const eyeTexture = new THREE.CanvasTexture(eyeCanvas);
  eyeTexture.colorSpace = THREE.SRGBColorSpace;
  const eyeMaterial = new THREE.MeshBasicMaterial({ map: eyeTexture, transparent: true, alphaTest: 0.1,
    depthWrite: false, polygonOffset: true, polygonOffsetFactor: -4, toneMapped: false });
  robot.add(new THREE.Mesh(new DecalGeometry(hit.object, hit.point, new THREE.Euler(0, Math.PI / 2, 0),
    new THREE.Vector3(0.15, 0.075, 0.08)), eyeMaterial));
  // Robot +X is its forward direction. A level orthographic camera keeps technical views comparable.
  const camera = new THREE.OrthographicCamera(-1, 1, 1, -1, 0.01, 20);
  camera.position.set(4, 0.28, 0);
  camera.lookAt(0, 0, 0);
  camera.updateMatrixWorld(true);
  const viewRotation = camera.quaternion.clone().invert();
  let maxX = 0, maxY = 0;
  const bounds = [];
  for (let frame = 0; frame < FRAMES; frame++) {
    robot.rotation.y = frame * Math.PI * 2 / FRAMES;
    robot.updateMatrixWorld(true);
    const box = new THREE.Box3().setFromObject(robot), local = new THREE.Box3();
    for (const x of [box.min.x, box.max.x]) for (const y of [box.min.y, box.max.y]) for (const z of [box.min.z, box.max.z]) {
      local.expandByPoint(new THREE.Vector3(x, y, z).applyQuaternion(viewRotation));
    }
    maxX = Math.max(maxX, Math.abs(local.min.x), Math.abs(local.max.x));
    maxY = Math.max(maxY, Math.abs(local.min.y), Math.abs(local.max.y));
    bounds.push({ min: local.min.toArray(), max: local.max.toArray() });
  }
  // At least 8 pixels of empty border, even at the widest angle.
  const halfHeight = Math.max(maxY / (1 - 16 / HEIGHT), maxX / (WIDTH / HEIGHT) / (1 - 16 / WIDTH));
  camera.top = halfHeight;
  camera.bottom = -halfHeight;
  camera.right = halfHeight * WIDTH / HEIGHT;
  camera.left = -camera.right;
  camera.updateProjectionMatrix();
  const low = document.createElement('canvas');
  low.width = WIDTH; low.height = HEIGHT;
  const ctx = low.getContext('2d', { willReadFrequently: true });
  ctx.imageSmoothingEnabled = true;
  ctx.imageSmoothingQuality = 'high';
  window.takuInfo = { width: WIDTH, height: HEIGHT, frames: FRAMES, background: BACKGROUND,
    style: 'dyna-white-shell-silver-joints-dark-eyes',
    appearanceReferences: ['https://www.dyna.co/assets/research/we-ingredients-taku-render.png',
      'https://www.dyna.co/_next/static/chunks/0-g.yti9m7d3n.js'],
    meshCount: renderedMeshes.length, halfHeight, bounds };
  window.renderFrame = frame => {
    robot.rotation.y = frame * Math.PI * 2 / FRAMES;
    renderer.render(scene, camera);
    ctx.drawImage(renderer.domElement, 0, 0, WIDTH, HEIGHT);
    const rgba = ctx.getImageData(0, 0, WIDTH, HEIGHT).data;
    let raw = '';
    for (let i = 0; i < rgba.length; i++) raw += String.fromCharCode(rgba[i]);
    return { rgba: btoa(raw), png: low.toDataURL('image/png'), highPng: renderer.domElement.toDataURL('image/png') };
  };
  window.takuReady = true;
} catch (error) {
  window.takuError = String(error.stack || error);
  throw error;
}
