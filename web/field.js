import * as T from 'three'
import { OrbitControls } from 'three/addons/controls/OrbitControls.js'

// Each vertex stores a radius, an azimuth and a vertical scatter seed.
const vertexShader = `
uniform float t, power, wave, strength, scale, bands[8];
varying vec3 tint;
void main(){
  float u = position.x;
  float z = position.z;
  float angle = position.y + t * (.055 + .19 * pow(1.-u, 2.));
  float amp = bands[int(floor(u*8.))];
  float arm = angle*3. + u*10. - t*.14;
  float ripple = sin(arm + 1.7*sin(u*8. - t*.23));
  float pulse = exp(-85.*pow(abs(u-wave),2.));
  float filament = .5+.5*cos(u*330. + 2.*sin(arm) + 1.2*sin(7.*angle));
  float radius = 1.12 + u*4.25 + .09*ripple + amp*.14 + pulse*.22;
  float height = .13*ripple + sin(angle*2. + u*7.)*(.09+.33*u)
               + (.13+power*.22)*sin(arm*2.+t*.42)*sin(u*9.)
               + z*(.07+.31*u+.07*power) + amp*.4 + pulse*.74;
  vec3 p = vec3(cos(angle)*radius, height, sin(angle)*radius);
  vec4 view = modelViewMatrix * vec4(p,1.);
  gl_Position = projectionMatrix * view;
  float rim = exp(-u*16.);
  float dust = fract(position.y*4321.3);
  gl_PointSize = clamp(scale*(1.1 + 1.7*dust + 2.*pulse)/-view.z, 1., 9.);
  vec3 ice = mix(vec3(.055,.25,.78),vec3(.49,.86,1.),.5+.5*ripple);
  ice = mix(ice,vec3(.78,.96,1.),rim);
  tint = mix(ice,vec3(1.,.34,.055),clamp(pulse*1.6+strength*.67,0.,1.))
         * (.2+.8*filament)*(.22+.78*dust)*(.48+rim+power*.16+pulse)
         * (1.-smoothstep(.72,1.,u)) * exp(-abs(z)*.52);
}`

export function field(container) {
  const scene = new T.Scene()
  const camera = new T.PerspectiveCamera(42, 1, .1, 150)
  const renderer = new T.WebGLRenderer({alpha:true, antialias:true})
  container.append(renderer.domElement)
  const orbit = new OrbitControls(camera, renderer.domElement)
  orbit.enableDamping = true
  orbit.enablePan = false
  orbit.autoRotateSpeed = .35
  orbit.minDistance = 4
  orbit.maxDistance = 36
  const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches
  const uniforms = {
    t:{value:0}, power:{value:0}, wave:{value:3}, strength:{value:0},
    scale:{value:10}, bands:{value:new Float32Array(8)}, opacity:{value:.16}
  }
  const geometry = new T.BufferGeometry()
  const count = innerWidth < 720 ? 78000 : 160000
  const xyz = new Float32Array(count*3)
  for (let i=0; i<xyz.length; i+=3) {
    xyz[i] = Math.min(.99999,Math.pow(Math.random(),1.24))
    xyz[i+1] = Math.random()*Math.PI*2
    xyz[i+2] = (Math.random()+Math.random()+Math.random()-1.5)*1.65
  }
  geometry.setAttribute('position',new T.BufferAttribute(xyz,3))
  const disc = new T.Points(geometry,new T.ShaderMaterial({
    uniforms, vertexShader, transparent:true, depthWrite:false, blending:T.AdditiveBlending,
    fragmentShader:`varying vec3 tint;
      uniform float opacity;
      void main(){
        vec2 p = gl_PointCoord-.5;
        gl_FragColor = vec4(tint, opacity*exp(-14.*dot(p,p)));
      }`
  }))
  disc.frustumCulled = false
  disc.rotation.z = -.16
  scene.add(disc)
  const stars = new T.BufferGeometry()
  const sky = new Float32Array(12000)
  for(let i=0;i<sky.length;i+=3)
    new T.Vector3().randomDirection().multiplyScalar(44+Math.random()*40).toArray(sky,i)
  stars.setAttribute('position',new T.BufferAttribute(sky,3))
  scene.add(new T.Points(stars,new T.PointsMaterial({color:0x9cbde0,size:.10,transparent:true,opacity:.56})))

  function reset(){
    orbit.reset()
    camera.position.set(0, .45, 1).normalize().multiplyScalar(Math.max(9, 12/camera.aspect))
    orbit.maxDistance = Math.max(36, camera.position.length()*1.5)
    orbit.update()
  }
  function resize(){
    camera.aspect = innerWidth/innerHeight
    camera.updateProjectionMatrix()
    renderer.setPixelRatio(Math.min(2,devicePixelRatio))
    renderer.setSize(innerWidth,innerHeight)
    uniforms.scale.value = renderer.getPixelRatio()*Math.min(innerHeight/68,innerWidth/85)
    reset()
  }
  resize()
  window.addEventListener('resize',resize)
  let frame = {}, start = -100, last = 0
  renderer.setAnimationLoop(ms=>{
    const dt = Math.min(.1,(ms-last)/1000)
    last = ms
    const ease = 1-Math.exp(-dt*6)
    const live = !!frame.bands
    const active = frame.state === 'motion'
    const energy = live && frame.threshold ? Math.min(2,frame.score/frame.threshold) : 0
    uniforms.t.value += dt*(reduced ? 0 : 1)
    uniforms.wave.value = live && !reduced ? (ms-start)/1650-.1 : 3
    for (const [key,goal] of [['opacity',live?.94:.16],['power',energy],['strength',active?1:0]])
      uniforms[key].value += (goal-uniforms[key].value)*ease
    const values = uniforms.bands.value
    for (let i=0;i<8;i++){
      const goal = live ? Math.min(1,frame.bands[i]*8-1) : 0
      values[i] += (goal-values[i])*ease
    }
    orbit.autoRotate = !reduced && document.body.classList.contains('cinema')
    orbit.update(dt)
    renderer.render(scene,camera)
  })
  return {reset, update(next){
    if(next.state==='motion' && frame.state!=='motion') start=performance.now()
    frame = next
  }}
}
