import * as THREE from './three.module.js'

// ---------------------------------------------------------------------------
// NatureView · JS 版（Three.js）
// 目标画面：浅滩青绿 → 深蓝的海面、桥与灯塔的倒影、大积云、海上列车。
// ---------------------------------------------------------------------------

const renderer = new THREE.WebGLRenderer({ antialias: true })
renderer.setPixelRatio(Math.min(devicePixelRatio, 2))
renderer.setSize(innerWidth, innerHeight)
renderer.toneMapping = THREE.NeutralToneMapping
renderer.toneMappingExposure = 1.06
renderer.outputColorSpace = THREE.SRGBColorSpace
document.body.appendChild(renderer.domElement)

const scene = new THREE.Scene()
scene.fog = new THREE.FogExp2(0x9fd0f0, 0.00085)

const camera = new THREE.PerspectiveCamera(50, innerWidth / innerHeight, 0.4, 12000)
camera.position.set(14, 5.2, -46)

const sun = new THREE.Vector3(0.62, 0.42, -0.55).normalize()
const WATER_Y = 0.0
const SHORE_Z = 26.0

// --- 天空 -------------------------------------------------------------------
const skyUniforms = {
  sun: { value: sun },
  time: { value: 0 },
  top: { value: new THREE.Color(0x1f74d6) },
  horizon: { value: new THREE.Color(0xcfeaff) },
}
const sky = new THREE.Mesh(
  new THREE.SphereGeometry(9000, 64, 40),
  new THREE.ShaderMaterial({
    side: THREE.BackSide,
    depthWrite: false,
    uniforms: skyUniforms,
    vertexShader: `
      varying vec3 vDir;
      void main() {
        vDir = position;
        gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
      }`,
    fragmentShader: `
      varying vec3 vDir;
      uniform vec3 sun, top, horizon;
      uniform float time;

      float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
      float noise(vec2 p) {
        vec2 i = floor(p), f = fract(p);
        f = f * f * (3.0 - 2.0 * f);
        return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
                   mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
      }
      float fbm(vec2 p) {
        float a = 0.5, s = 0.0;
        for (int i = 0; i < 5; i++) { s += a * noise(p); p = p * 2.07 + 7.3; a *= 0.5; }
        return s;
      }

      void main() {
        vec3 d = normalize(vDir);
        float h = max(d.y, 0.0);
        vec3 col = mix(horizon, top, pow(h, 0.55));

        // 两层积云：大形状 + 细节，靠高度做暖顶/冷底。
        vec2 uv = vec2(atan(d.z, d.x) * 2.4, d.y * 7.5);
        float base = fbm(uv + vec2(time * 0.004, 0.0));
        float detail = fbm(uv * 2.9 + vec2(4.1, 1.7));
        float field = base * 0.82 + detail * 0.18;
        float band = smoothstep(0.015, 0.10, d.y) * (1.0 - smoothstep(0.30, 0.80, d.y));
        float cloud = smoothstep(0.50, 0.62, field) * band;

        float topness = smoothstep(0.50, 0.78, field);
        vec3 lit = mix(vec3(0.55, 0.64, 0.82), vec3(1.0, 0.995, 0.97), topness);
        lit += vec3(1.0, 0.93, 0.80) * pow(max(dot(d, sun), 0.0), 8.0) * 0.25;
        col = mix(col, lit, cloud * 0.95);

        col += vec3(1.0, 0.94, 0.82) * smoothstep(0.9994, 0.9999, dot(d, sun)) * 2.2;
        col += vec3(1.0, 0.85, 0.62) * pow(max(dot(d, sun), 0.0), 300.0) * 0.5;
        gl_FragColor = vec4(col, 1.0);
      }`,
  })
)
scene.add(sky)

// --- 海面（浅滩青绿 → 深蓝） --------------------------------------------------
const seaUniforms = {
  sun: { value: sun },
  time: { value: 0 },
  cameraPos: { value: camera.position },
  shoreZ: { value: SHORE_Z },
  deep: { value: new THREE.Color(0x0a4b86) },
  mid: { value: new THREE.Color(0x1f9fbf) },
  shallow: { value: new THREE.Color(0x54d6cf) },
  sand: { value: new THREE.Color(0xd9c79a) },
  skyLow: { value: new THREE.Color(0xcfeaff) },
  skyTop: { value: new THREE.Color(0x1f74d6) },
}
const sea = new THREE.Mesh(
  new THREE.PlaneGeometry(6000, 6000, 240, 240),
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
        float h = wave(p, normalize(vec2(1.0, 0.35)), 0.045, 0.85, 0.20)
                + wave(p, normalize(vec2(-0.55, 1.0)), 0.105, 1.35, 0.11)
                + wave(p, normalize(vec2(0.3, -0.9)), 0.24, 2.0, 0.045);
        world.y += h;
        float e = 0.35;
        float hx = wave(p + vec2(e, 0.0), normalize(vec2(1.0, 0.35)), 0.045, 0.85, 0.20)
                 - wave(p - vec2(e, 0.0), normalize(vec2(1.0, 0.35)), 0.045, 0.85, 0.20);
        float hz = wave(p + vec2(0.0, e), normalize(vec2(-0.55, 1.0)), 0.105, 1.35, 0.11)
                 - wave(p - vec2(0.0, e), normalize(vec2(-0.55, 1.0)), 0.105, 1.35, 0.11);
        vNormal = normalize(vec3(-hx * 2.2, 1.0, -hz * 2.2));
        vWorld = world.xyz;
        gl_Position = projectionMatrix * viewMatrix * world;
      }`,
    fragmentShader: `
      uniform vec3 sun, cameraPos, deep, mid, shallow, sand, skyLow, skyTop;
      uniform float time, shoreZ;
      varying vec3 vWorld;
      varying vec3 vNormal;

      void main() {
        vec3 view = normalize(cameraPos - vWorld);
        vec3 n = normalize(vNormal);
        float fresnel = pow(1.0 - max(dot(view, n), 0.0), 4.0);

        // 离岸越远水越深：岸边沙色 → 青绿 → 中蓝 → 深蓝。
        float depth = max(vWorld.z - shoreZ, 0.0);
        vec3 water = mix(sand, shallow, smoothstep(0.0, 14.0, depth));
        water = mix(water, mid, smoothstep(14.0, 90.0, depth));
        water = mix(water, deep, smoothstep(90.0, 420.0, depth));

        // 岸线白沫。
        float foamBand = 1.0 - smoothstep(2.0, 22.0, depth);
        float foam = foamBand * smoothstep(0.35, 0.9,
          sin(vWorld.x * 0.35 + vWorld.z * 0.8 + time * 1.6) * 0.5 + 0.5);
        water = mix(water, vec3(0.96, 0.98, 1.0), foam * 0.75);

        vec3 reflected = reflect(-view, n);
        vec3 skyRef = mix(skyLow, skyTop, 0.55);
        vec3 color = mix(water, skyRef, 0.10 + fresnel * 0.62);

        float spec = pow(max(dot(reflected, sun), 0.0), 380.0);
        color += vec3(1.0, 0.96, 0.86) * spec * 1.6;
        color += vec3(0.9, 0.95, 1.0) * pow(max(dot(reflected, sun), 0.0), 50.0) * 0.05;
        gl_FragColor = vec4(color, 1.0);
      }`,
  })
)
sea.rotation.x = -Math.PI / 2
sea.position.y = WATER_Y
scene.add(sea)

// --- 沙滩 -------------------------------------------------------------------
const beach = new THREE.Mesh(
  new THREE.PlaneGeometry(3200, SHORE_Z + 40),
  new THREE.MeshStandardMaterial({ color: 0xe2d3a8, roughness: 1.0 })
)
beach.rotation.x = -Math.PI / 2
beach.position.set(0, WATER_Y + 0.06, (SHORE_Z - 40) * 0.5 - 20)
scene.add(beach)

// --- 桥 ---------------------------------------------------------------------
const concrete = new THREE.MeshStandardMaterial({ color: 0xe6e1d4, roughness: 0.9 })
const teak = new THREE.MeshStandardMaterial({ color: 0x8a6543, roughness: 0.75 })
const rail = new THREE.MeshStandardMaterial({ color: 0xb8b2a6, roughness: 0.4, metalness: 0.6 })
const bridge = new THREE.Group()
const DECK_Y = 10.0
const BRIDGE_X = -30
const deck = new THREE.Mesh(new THREE.BoxGeometry(7.0, 1.0, 2400), teak)
deck.position.set(BRIDGE_X, DECK_Y, 760)
bridge.add(deck)
for (const side of [-3.4, 3.4]) {
  const railBeam = new THREE.Mesh(new THREE.BoxGeometry(0.12, 0.9, 2400), rail)
  railBeam.position.set(BRIDGE_X + side, DECK_Y + 0.95, 760)
  bridge.add(railBeam)
}
for (let z = -420; z < 1600; z += 46) {
  const pier = new THREE.Mesh(new THREE.BoxGeometry(5.6, 9.6, 3.0), concrete)
  pier.position.set(BRIDGE_X, DECK_Y - 5.4, z)
  bridge.add(pier)
  const cap = new THREE.Mesh(new THREE.BoxGeometry(6.6, 0.7, 3.6), concrete)
  cap.position.set(BRIDGE_X, DECK_Y - 0.9, z)
  bridge.add(cap)
}
scene.add(bridge)

// --- 列车 -------------------------------------------------------------------
function makeCar(color) {
  const car = new THREE.Group()
  const body = new THREE.Mesh(new THREE.BoxGeometry(2.9, 2.5, 15.0),
    new THREE.MeshStandardMaterial({ color, roughness: 0.42, metalness: 0.08 }))
  body.position.y = 1.9
  const stripe = new THREE.Mesh(new THREE.BoxGeometry(2.96, 0.55, 15.02),
    new THREE.MeshStandardMaterial({ color: 0xeef3f4, roughness: 0.5 }))
  stripe.position.y = 1.25
  const roof = new THREE.Mesh(new THREE.BoxGeometry(3.08, 0.22, 15.1),
    new THREE.MeshStandardMaterial({ color: 0xdcd8ce, roughness: 0.6 }))
  roof.position.y = 3.25
  const windows = []
  for (let i = 0; i < 6; i++) {
    const w = new THREE.Mesh(new THREE.BoxGeometry(2.94, 0.85, 1.45),
      new THREE.MeshStandardMaterial({ color: 0x2a3b4d, roughness: 0.15, metalness: 0.5 }))
    w.position.set(0, 2.15, -6.2 + i * 2.4)
    windows.push(w)
  }
  const skirt = new THREE.Mesh(new THREE.BoxGeometry(2.7, 0.7, 14.2),
    new THREE.MeshStandardMaterial({ color: 0x25303a, roughness: 0.8 }))
  skirt.position.y = 0.45
  car.add(body, stripe, roof, skirt, ...windows)
  return car
}
const train = new THREE.Group()
train.add(makeCar(0x5f9fc4), makeCar(0x5f9fc4))
train.children[1].position.z = -17.5
scene.add(train)

// --- 灯塔小岛 ---------------------------------------------------------------
const island = new THREE.Group()
const rock = new THREE.Mesh(new THREE.ConeGeometry(52, 16, 26),
  new THREE.MeshStandardMaterial({ color: 0x5d6b4c, roughness: 1.0 }))
rock.position.y = 3.0
const grass = new THREE.Mesh(new THREE.ConeGeometry(34, 10, 22),
  new THREE.MeshStandardMaterial({ color: 0x6f8a4e, roughness: 1.0 }))
grass.position.y = 8.0
const tower = new THREE.Mesh(new THREE.CylinderGeometry(3.2, 4.4, 32, 18),
  new THREE.MeshStandardMaterial({ color: 0xf4f0e6, roughness: 0.7 }))
tower.position.y = 26
const band = new THREE.Mesh(new THREE.CylinderGeometry(3.6, 3.7, 2.2, 18),
  new THREE.MeshStandardMaterial({ color: 0xb43b2e, roughness: 0.7 }))
band.position.y = 24
const lamp = new THREE.Mesh(new THREE.CylinderGeometry(3.0, 3.0, 3.6, 18),
  new THREE.MeshStandardMaterial({ color: 0x22303c, emissive: 0xffdf9e, emissiveIntensity: 1.6 }))
lamp.position.y = 43.5
const cap = new THREE.Mesh(new THREE.ConeGeometry(4.0, 4.6, 18),
  new THREE.MeshStandardMaterial({ color: 0x8c3a2e, roughness: 0.8 }))
cap.position.y = 47.5
island.add(rock, grass, tower, band, lamp, cap)
island.position.set(260, 0, 620)
scene.add(island)

// --- 倒影（镜像组，廉价但有效） ----------------------------------------------
function makeReflection(source, opacity) {
  const group = source.clone(true)
  group.traverse(obj => {
    if (!obj.isMesh) return
    obj.material = obj.material.clone()
    obj.material.transparent = true
    obj.material.opacity = opacity
    obj.material.depthWrite = false
  })
  group.scale.y = -1
  return group
}
const bridgeReflection = makeReflection(bridge, 0.28)
bridgeReflection.position.y = WATER_Y * 2
const islandReflection = makeReflection(island, 0.3)
islandReflection.position.y = WATER_Y * 2
scene.add(bridgeReflection, islandReflection)

// --- 光照 -------------------------------------------------------------------
scene.add(new THREE.HemisphereLight(0xcfeaff, 0x2f5560, 1.0))
const dir = new THREE.DirectionalLight(0xfff2dd, 2.8)
dir.position.copy(sun).multiplyScalar(500)
scene.add(dir)

// --- 相机 / 交互 -------------------------------------------------------------
let yaw = 0.18, pitch = 0.0, radius = 58, dragging = false, lastX = 0, lastY = 0
renderer.domElement.addEventListener('pointerdown', e => { dragging = true; lastX = e.clientX; lastY = e.clientY })
addEventListener('pointerup', () => { dragging = false })
addEventListener('pointermove', e => {
  if (!dragging) return
  yaw -= (e.clientX - lastX) * 0.004
  pitch = Math.max(-0.2, Math.min(0.3, pitch - (e.clientY - lastY) * 0.002))
  lastX = e.clientX; lastY = e.clientY
})
addEventListener('wheel', e => { radius = Math.max(24, Math.min(160, radius + e.deltaY * 0.05)) }, { passive: true })
addEventListener('resize', () => {
  camera.aspect = innerWidth / innerHeight
  camera.updateProjectionMatrix()
  renderer.setSize(innerWidth, innerHeight)
})

const clock = new THREE.Clock()
const SPAN = 1400

function animate() {
  const t = clock.getElapsedTime()
  skyUniforms.time.value = t
  seaUniforms.time.value = t

  // 列车沿桥循环，倒影跟着走。
  const travel = (t * 34) % SPAN
  const trainZ = -320 + travel
  train.position.set(BRIDGE_X, DECK_Y + 0.75, trainZ)
  bridgeReflection.position.z = 0
  bridgeReflection.position.y = WATER_Y * 2
  islandReflection.position.y = WATER_Y * 2

  const focus = new THREE.Vector3(BRIDGE_X + 8, DECK_Y - 2, trainZ + 60)
  camera.position.set(
    focus.x + Math.cos(yaw) * radius,
    Math.max(2.4, focus.y + 6 + pitch * radius),
    focus.z + Math.sin(-yaw) * radius
  )
  camera.lookAt(focus)

  renderer.render(scene, camera)
  requestAnimationFrame(animate)
}
animate()
