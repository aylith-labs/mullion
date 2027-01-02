// A 3D model that can be turned around: glTF and GLB, OBJ and STL. It is drawn when
// something changes, and not otherwise.

import { name, source } from '../host.js';
import { fail, failToOpen, iconButton, onZoom, setButton, shown } from '../shared.js';
import * as THREE from 'three';
import { OrbitControls } from './three/addons/controls/OrbitControls.js';
import { RoomEnvironment } from './three/addons/environments/RoomEnvironment.js';

const canvas = document.querySelector('canvas');
const bar = document.querySelector('.bar');
canvas.setAttribute('aria-label', name);

let renderer;
try {
    renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
} catch (error) {
    console.warn(error);
    fail('3D models need graphics acceleration, which isn’t available here.');
    throw error;
}
renderer.toneMapping = THREE.NeutralToneMapping;

const scene = new THREE.Scene();
const light = new THREE.PMREMGenerator(renderer);
scene.environment = light.fromScene(new RoomEnvironment(), 0.04).texture;
light.dispose();
// At full strength a white model has no shadows left.
scene.environmentIntensity = 0.75;

const camera = new THREE.PerspectiveCamera(40, 1, 0.01, 1000);
const controls = new OrbitControls(camera, canvas);
controls.enableDamping = true;
controls.listenToKeyEvents(canvas);
controls.addEventListener('change', draw);

const timer = new THREE.Timer();
let mixer = null, playing = false;
let waiting = false;

function draw() {
    if (!waiting) {
        waiting = true;
        requestAnimationFrame(() => {
            waiting = false;
            timer.update();
            if (mixer && playing) {
                mixer.update(Math.min(timer.getDelta(), 0.1));
            }
            // Says so itself when that moved the camera.
            controls.update();
            renderer.render(scene, camera);
            if (mixer && playing) {
                draw();
            }
        });
    }
}

function ground() {
    scene.background = new THREE.Color(getComputedStyle(document.body).backgroundColor);
    draw();
}
addEventListener('themechange', ground);
ground();

new ResizeObserver(() => {
    const { clientWidth: width, clientHeight: height } = canvas.parentElement;
    if (width && height) {
        renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
        renderer.setSize(width, height, false);
        camera.aspect = width / height;
        camera.updateProjectionMatrix();
        draw();
    }
}).observe(canvas.parentElement);

// --- reading it

const folder = source && new URL('.', source).href;
const manager = new THREE.LoadingManager();
// What a model is made of may be in the files beside it, and nowhere else.
manager.setURLModifier(url => {
    if (/^(blob|data):/i.test(url)) {
        return url;
    }
    const resolved = new URL(url, folder).href;
    return resolved.startsWith(folder) || resolved.startsWith(new URL('.', import.meta.url).href) ? resolved : 'data:,';
});

// The pictures on an OBJ arrive after it is drawn. One that doesn't would leave black.
manager.onLoad = () => {
    scene.traverse(({ material }) => {
        for (const one of [material ?? []].flat()) {
            for (const key in one) {
                if (one[key]?.isTexture && !one[key].image) {
                    one[key] = null;
                    one.needsUpdate = true;
                }
            }
        }
    });
    draw();
};

class Unsupported extends Error {}

async function readGltf(data) {
    const [{ GLTFLoader }, { DRACOLoader, DRACO_GLTF_CONFIG }, { MeshoptDecoder }] = await Promise.all([
        import('./three/addons/loaders/GLTFLoader.js'),
        import('./three/addons/loaders/DRACOLoader.js'),
        import('./three/addons/libs/meshopt_decoder.module.js'),
    ]);
    const draco = new DRACOLoader(manager).setDecoderPath(DRACO_GLTF_CONFIG);
    const loader = new GLTFLoader(manager).setDRACOLoader(draco).setMeshoptDecoder(MeshoptDecoder);
    try {
        const gltf = await loader.parseAsync(data, folder);
        return { object: gltf.scene, clips: gltf.animations };
    } catch (error) {
        throw /KTX2/.test(error?.message) ? new Unsupported('This model has KTX2 textures, which can’t be shown here.') : error;
    } finally {
        draco.dispose();
    }
}

async function readObj(data) {
    const [{ OBJLoader }, { MTLLoader }] = await Promise.all([
        import('./three/addons/loaders/OBJLoader.js'),
        import('./three/addons/loaders/MTLLoader.js'),
    ]);
    const text = new TextDecoder().decode(data);
    const loader = new OBJLoader(manager);
    const library = /^mtllib[ \t]+(.+)$/m.exec(text)?.[1].trim();
    if (library) {
        try {
            const materials = await new MTLLoader(manager).setPath(folder).loadAsync(library);
            materials.preload();
            loader.setMaterials(materials);
        } catch (error) {
            // Its colors are lost, and its shape isn't.
            console.warn(error);
        }
    }
    return { object: loader.parse(text) };
}

async function readStl(data) {
    const { STLLoader } = await import('./three/addons/loaders/STLLoader.js');
    const geometry = new STLLoader(manager).parse(data);
    // Many programs leave the direction of each surface out, as zeros.
    const normal = geometry.attributes.normal;
    for (let i = 0; i < normal.count; i += 3) {
        if (!(Math.hypot(normal.getX(i), normal.getY(i), normal.getZ(i)) > 0.5)) {
            geometry.computeVertexNormals();
            break;
        }
    }
    const colored = geometry.hasColors;
    const mesh = new THREE.Mesh(geometry, new THREE.MeshStandardMaterial({ color: colored ? 0xffffff : 0xb8bcc4, roughness: 0.6, metalness: 0.1, vertexColors: !!colored, side: THREE.DoubleSide }));
    // Made for a printer, where up is Z.
    mesh.rotation.x = -Math.PI / 2;
    return { object: mesh };
}

const readers = { gltf: readGltf, glb: readGltf, obj: readObj, stl: readStl };

// --- showing it

const home = { position: new THREE.Vector3(), target: new THREE.Vector3() };

function frame(object) {
    object.updateMatrixWorld(true);
    const box = new THREE.Box3().setFromObject(object);
    const sphere = box.getBoundingSphere(new THREE.Sphere());
    if (box.isEmpty() || !(sphere.radius > 0) || !Number.isFinite(sphere.radius)) {
        return false;
    }
    const half = THREE.MathUtils.degToRad(camera.fov / 2);
    const distance = sphere.radius / Math.sin(Math.min(half, Math.atan(Math.tan(half) * camera.aspect))) * 1.05;
    home.target.copy(sphere.center);
    home.position.set(0.55, 0.4, 1).normalize().multiplyScalar(distance).add(sphere.center);
    camera.near = distance / 1000;
    camera.far = distance * 100;
    camera.updateProjectionMatrix();
    controls.minDistance = sphere.radius / 50;
    controls.maxDistance = distance * 10;
    reset();
    return true;
}

function reset() {
    camera.position.copy(home.position);
    controls.target.copy(home.target);
    controls.update();
    draw();
}

function zoom(by) {
    const away = camera.position.clone().sub(controls.target);
    const distance = Math.max(controls.minDistance, Math.min(controls.maxDistance, away.length() / by));
    camera.position.copy(controls.target).add(away.setLength(distance));
    controls.update();
    draw();
}

function play(button, on) {
    playing = on;
    setButton(button, on ? 'pause' : 'play', on ? 'Pause animation' : 'Play animation');
    timer.update();
    draw();
}

// The arrow keys turn it, and with Shift they move it. OrbitControls has it the other way
// around, and only the first.
canvas.addEventListener('keydown', event => {
    const by = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[event.key];
    if (by && !event.ctrlKey && !event.altKey && !event.metaKey) {
        event.preventDefault();
        event.stopImmediatePropagation();
        const away = camera.position.clone().sub(controls.target);
        if (event.shiftKey) {
            const step = away.length() * 0.05;
            const move = new THREE.Vector3().setFromMatrixColumn(camera.matrix, 0).multiplyScalar(by[0] * step)
                .addScaledVector(new THREE.Vector3().setFromMatrixColumn(camera.matrix, 1), -by[1] * step);
            camera.position.add(move);
            controls.target.add(move);
        } else {
            const turned = new THREE.Spherical().setFromVector3(away);
            turned.theta += by[0] * 0.15;
            turned.phi += by[1] * 0.15;
            turned.makeSafe();
            camera.position.setFromSpherical(turned).add(controls.target);
        }
        controls.update();
        draw();
    }
}, true);

async function load() {
    const kind = /\.([a-z0-9]+)$/i.exec(source.pathname)?.[1].toLowerCase();
    const read = readers[kind];
    if (!read) {
        throw new Unsupported('This kind of 3D file can’t be shown here. glTF, GLB, OBJ and STL can.');
    }
    const response = await fetch(source);
    if (!response.ok) {
        throw new Error(`${response.status}`);
    }
    const { object, clips = [] } = await read(await response.arrayBuffer());
    scene.add(object);
    if (!frame(object)) {
        throw new Unsupported('There is nothing to see in this model. It has no surfaces.');
    }

    if (clips.length) {
        mixer = new THREE.AnimationMixer(object);
        mixer.clipAction(clips[0]).play();
        const button = iconButton('pause', 'Pause animation', () => play(button, !playing));
        bar.append(button);
        // Someone who asked Windows or macOS for less motion starts it themselves.
        play(button, !matchMedia('(prefers-reduced-motion: reduce)').matches);
    }
    bar.append(
        iconButton('minus', 'Zoom out', () => zoom(1 / 1.2)),
        iconButton('plus', 'Zoom in', () => zoom(1.2)),
        iconButton('reset', 'Reset view', reset),
    );
    onZoom(canvas, { by: zoom, reset });
    canvas.addEventListener('dblclick', reset);
    requestAnimationFrame(() => requestAnimationFrame(shown));
    canvas.focus();
}

canvas.addEventListener('webglcontextlost', () => fail('The graphics card stopped while showing this model. Reload to try again.'));
if (source) {
    load().catch(error => {
        console.warn(error);
        if (error instanceof Unsupported) {
            fail(error.message);
        } else {
            failToOpen(source, 'This model didn’t open. The file is damaged, or a file beside it is missing.');
        }
    });
} else {
    failToOpen(source);
}
