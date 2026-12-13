import * as THREE from './three.module.js'

// ---------------------------------------------------------------------------
// NatureView, rewritten in JavaScript on top of Three.js.
// First pass: a "beyond the blue"-style sea set — sky, turquoise water,
// viaduct, a moving train and a lighthouse — to be grown from here.
// ---------------------------------------------------------------------------

const renderer = new THREE.WebGLRenderer({ antialias: true })
renderer.setPixelRatio(Math.min(devicePixelRatio, 2))
renderer.setSize(innerWidth, innerHeight)
renderer.toneMapping = THREE.NeutralToneMapping
renderer.toneMappingExposure = 1.05
renderer.outputColorSpace = THREE.SRGBColorSpace
document.body.appendChild(renderer.domElement)

const scene = new THREE.Scene()
scene.fog = new THREE.FogExp2(0x83c1eb, 0.00105)

const camera = new THREE.PerspectiveCamera(52, innerWidth / innerHeight, 0.5, 9000)
camera.position.set(8, 6.5, -40)

const sun = new THREE.Vector3(0.55, 0.52, -0.65).normalize()

// --- sky -------------------------------------------------------------------
const skyUniforms = {
  sun: { value: sun },
  top: { value: new THREE.Color(0x1b6fd0) },
  horizon: { value: new THREE.Color(0xbfe6ff) },
  time: { value: 0 },
}
const sky = new THREE.Mesh(
  new THREE.SphereGeometry(6000, 48, 32),
  new THREE.ShaderMaterial({
    side: THREE.BackSide,
    depthWrite: false,
    uniforms: skyUniforms,
    vertexShader: `
      varying vec3 vDir;
      void main() {
        vDir = normalize(position);
        gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
      }`,
    fragmentShader: `
      varying vec3 vDir;
      uniform vec3 sun;
      uniform vec3 top;
      uniform vec3 horizon;
      uniform float time;

      float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
      float noise(vec2 p) {
        vec2 i = floor(p), f = fract(p);
        f = f * f * (3.0 - 2.0 * f);
        return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
                   mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
      }
      float fbm(vec2 p) {
        return noise(p) * 0.55 + noise(p * 2.1 + 5.3) * 0.3 + noise(p * 4.3 + 1.7) * 0.15;
      }

      void main() {
        vec3 d = normalize(vDir);
        float h = max(d.y, 0.0);
        vec3 col = mix(horizon, top, pow(h, 0.62));

        // Painted cumulus band just above the horizon.
        vec2 uv = vec2(atan(d.z, d.x) * 1.6, d.y * 6.0);
        float cloud = fbm(uv + vec2(time * 0.01, 0.0));
        float band = smoothstep(0.02, 0.16, d.y) * (1.0 - smoothstep(0.35, 0.7, d.y));
        float amount = smoothstep(0.42, 0.72, cloud) * band;
        vec3 lit = mix(vec3(0.62, 0.70, 0.86), vec3(1.0, 0.99, 0.97),
                       smoothstep(0.45, 0.85, cloud));
        col = mix(col, lit, amount * 0.92);

        float disk = smoothstep(0.9993, 0.9998, dot(d, sun));
        col += vec3(1.0, 0.92, 0.78) * disk * 2.0;
        col += vec3(1.0, 0.85, 0.6) * pow(max(dot(d, sun), 0.0), 400.0) * 0.6;
        gl_FragColor = vec4(col, 1.0);
      }`,
  })
)
scene.add(sky)

// --- sea -------------------------------------------------------------------
const seaUniforms = {
  sun: { value: sun },
  time: { value: 0 },
  cameraPos: { value: camera.position },
  deep: { value: new THREE.Color(0x0d4f86) },
  shallow: { value: new THREE.Color(0x37c2c8) },
  skyTop: { value: new THREE.Color(0x1b6fd0) },
  skyLow: { value: new THREE.Color(0xbfe6ff) },
}
const sea = new THREE.Mesh(
  new THREE.PlaneGeometry(5200, 5200, 220, 220),
  new THREE.ShaderMaterial({
    uniforms: seaUniforms,
    vertexShader: `
      uniform float time;
      varying vec3 vWorld;
      varying vec3 vNormal;
      float wave(vec2 p, vec2 dir, float freq, float speed, float amp) {
        return sin(dot(p, dir) * freq + time * speed) * amp;
      }
      void main() {
        vec4 world = modelMatrix * vec4(position, 1.0);
        vec2 p = world.xz;
        float h = wave(p, normalize(vec2(1.0, 0.4)), 0.05, 0.9, 0.22)
                + wave(p, normalize(vec2(-0.6, 1.0)), 0.11, 1.35, 0.12)
                + wave(p, normalize(vec2(0.3, -0.9)), 0.23, 1.9, 0.05);
        world.y += h;
        float dx = wave(p + vec2(0.4, 0.0), normalize(vec2(1.0, 0.4)), 0.05, 0.9, 0.22)
                 - wave(p - vec2(0.4, 0.0), normalize(vec2(1.0, 0.4)), 0.05, 0.9, 0.22);
        vNormal = normalize(vec3(-dx * 1.6, 1.0, 0.0));
        vWorld = world.xyz;
        gl_Position = projectionMatrix * viewMatrix * world;
      }`,
    fragmentShader: `
      uniform vec3 sun;
      uniform vec3 cameraPos;
      uniform vec3 deep;
      uniform vec3 shallow;
      uniform vec3 skyTop;
      uniform vec3 skyLow;
      uniform float time;
      varying vec3 vWorld;
      varying vec3 vNormal;
      void main() {
        vec3 view = normalize(cameraPos - vWorld);
        float fresnel = pow(1.0 - max(dot(view, vNormal), 0.0), 4.0);
        float dist = length(vWorld.xz - cameraPos.xz);

        // Shallow water near the camera, deep water towards the horizon.
        float shallowMix = 1.0 - smoothstep(30.0, 260.0, dist);
        vec3 body = mix(deep, shallow, shallowMix * 0.85);
        vec3 skyReflection = mix(skyLow, skyTop, 0.55);
        vec3 color = mix(body, skyReflection, 0.18 + fresnel * 0.72);

        vec3 reflected = reflect(-view, vNormal);
        float spec = pow(max(dot(reflected, sun), 0.0), 420.0);
        color += vec3(1.0, 0.95, 0.85) * spec * 1.4;
        float glint = pow(max(dot(reflected, sun), 0.0), 60.0) * 0.06;
        color += vec3(0.9, 0.95, 1.0) * glint;
        gl_FragColor = vec4(color, 1.0);
      }`,
  })
)
sea.rotation.x = -Math.PI / 2
sea.position.y = 0
scene.add(sea)

// --- viaduct ---------------------------------------------------------------
const concrete = new THREE.MeshStandardMaterial({ color: 0xd8d3c6, roughness: 0.85 })
const railWood = new THREE.MeshStandardMaterial({ color: 0x7a5a3c, roughness: 0.8 })
const bridge = new THREE.Group()
const deckY = 9.0
const deck = new THREE.Mesh(new THREE.BoxGeometry(7.4, 1.2, 2200), railWood)
deck.position.set(-26, deckY, 700)
bridge.add(deck)
for (let z = -380; z < 1560; z += 46) {
  const pier = new THREE.Mesh(new THREE.BoxGeometry(6.2, 9.4, 3.4), concrete)
  pier.position.set(-26, deckY - 5.6, z)
  bridge.add(pier)
}
scene.add(bridge)

// --- train -----------------------------------------------------------------
function makeCar(bodyColor) {
  const car = new THREE.Group()
  const body = new THREE.Mesh(new THREE.BoxGeometry(3.0, 2.6, 15.5),
                              new THREE.MeshStandardMaterial({ color: bodyColor, roughness: 0.45 }))
  body.position.y = 1.9
  const roof = new THREE.Mesh(new THREE.BoxGeometry(3.2, 0.25, 15.7),
                              new THREE.MeshStandardMaterial({ color: 0xe8e4da, roughness: 0.6 }))
  roof.position.y = 3.3
  const windows = new THREE.Mesh(new THREE.BoxGeometry(3.06, 0.9, 12.5),
                                 new THREE.MeshStandardMaterial({ color: 0x24323f, roughness: 0.2, metalness: 0.4 }))
  windows.position.y = 2.2
  car.add(body, roof, windows)
  return car
}
const train = new THREE.Group()
train.add(makeCar(0x6fa9c8), makeCar(0x6fa9c8))
const trainCarA = train.children[0]
const trainCarB = train.children[1]
trainCarB.position.z = -17
scene.add(train)

// --- lighthouse ------------------------------------------------------------
const island = new THREE.Mesh(new THREE.ConeGeometry(46, 14, 24),
                              new THREE.MeshStandardMaterial({ color: 0x6b7a55, roughness: 1.0 }))
island.position.set(220, 2, 520)
scene.add(island)
const tower = new THREE.Mesh(new THREE.CylinderGeometry(3.4, 4.6, 30, 16),
                             new THREE.MeshStandardMaterial({ color: 0xf2eee4, roughness: 0.7 }))
tower.position.set(220, 23, 520)
const lamp = new THREE.Mesh(new THREE.CylinderGeometry(3.2, 3.2, 4.0, 16),
                            new THREE.MeshStandardMaterial({ color: 0x2b3a4a, emissive: 0xffe2a8, emissiveIntensity: 1.2 }))
lamp.position.set(220, 38, 520)
const roof = new THREE.Mesh(new THREE.ConeGeometry(4.2, 5.0, 16),
                            new THREE.MeshStandardMaterial({ color: 0x8a3b2f, roughness: 0.8 }))
roof.position.set(220, 42.5, 520)
scene.add(tower, lamp, roof)

// --- light -----------------------------------------------------------------
scene.add(new THREE.HemisphereLight(0xbfe6ff, 0x3a5a6a, 0.85))
const dir = new THREE.DirectionalLight(0xfff0d8, 2.6)
dir.position.copy(sun).multiplyScalar(400)
scene.add(dir)

// --- controls --------------------------------------------------------------
let yaw = 0.32, pitch = -0.02, radius = 70, dragging = false, lastX = 0, lastY = 0
renderer.domElement.addEventListener('pointerdown', e => { dragging = true; lastX = e.clientX; lastY = e.clientY })
addEventListener('pointerup', () => { dragging = false })
addEventListener('pointermove', e => {
  if (!dragging) return
  yaw -= (e.clientX - lastX) * 0.004
  pitch = Math.max(-0.25, Math.min(0.35, pitch - (e.clientY - lastY) * 0.002))
  lastX = e.clientX; lastY = e.clientY
})
addEventListener('wheel', e => { radius = Math.max(28, Math.min(180, radius + e.deltaY * 0.05)) }, { passive: true })

addEventListener('resize', () => {
  camera.aspect = innerWidth / innerHeight
  camera.updateProjectionMatrix()
  renderer.setSize(innerWidth, innerHeight)
})

const clock = new THREE.Clock()
const trainSpan = 900

function animate() {
  const t = clock.getElapsedTime()
  skyUniforms.time.value = t
  seaUniforms.time.value = t

  // The train runs along the viaduct and wraps around.
  const travel = ((t * 38) % trainSpan)
  train.position.set(-26, deckY + 0.7, 300 + travel)
  trainCarA.position.set(0, 0, 0)
  trainCarB.position.set(0, 0, -17)

  const focus = new THREE.Vector3(-26, deckY + 2, 320 + travel * 0.6)
  camera.position.set(
    focus.x + Math.cos(yaw) * radius,
    focus.y + 8 + pitch * radius,
    focus.z + Math.sin(yaw) * radius * -1.0
  )
  camera.lookAt(focus)

  renderer.render(scene, camera)
  requestAnimationFrame(animate)
}
animate()
