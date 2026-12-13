import {field} from './field.js'

const $ = selector => document.querySelector(selector)
const text = (selector, value) => { $(selector).textContent = value }
const labels = {
  setup:'Configurar WiFi', connecting:'Conectando', connected:'En línea',
  reconnecting:'Reconectando', calibrating:'Calibrando', quiet:'En reposo',
  motion:'Movimiento', no_signal:'Sin señal', udp_error:'Error UDP', offline:'Sin conexión'
}
let view
try {
  view = field($('#field'))
} catch (error) {
  console.error(error)
}
let samples = [], deadline
const plot = $('#chart').getContext('2d')
const heat = $('#heat').getContext('2d')

function draw(row){
  plot.clearRect(0,0,720,112)
  heat.clearRect(0,0,480,112)
  if(!row.bands) return
  const max = Math.max(.05,row.threshold*1.5,...samples.map(s=>s.score))*1.12
  const y = n => 110-106*n/max
  plot.lineWidth = 2
  plot.setLineDash([6,7])
  plot.strokeStyle = '#c9d8ec80'
  plot.beginPath()
  plot.moveTo(0,y(row.threshold))
  plot.lineTo(720,y(row.threshold))
  plot.stroke()
  plot.setLineDash([])
  plot.lineWidth = 3
  plot.strokeStyle = row.state==='motion' ? '#ffb569' : '#8edbff'
  plot.beginPath()
  let prev
  for(const s of samples){
    const x = 720-(row.ms-s.ms)*.06
    if(!prev || s.ms-prev.ms>250) plot.moveTo(x,y(s.score))
    else plot.lineTo(x,y(s.score))
    if(!$('aside').hidden) s.bands.forEach((value,i)=>{
      heat.fillStyle = `hsl(${205-value*160} 89% ${Math.min(90,8+value*265)}%)`
      heat.fillRect(x*2/3-2,14*i,3,12)
    })
    prev = s
  }
  plot.stroke()
}

function update(row){
  clearTimeout(deadline)
  if(row.bands) {
    deadline = setTimeout(()=>update({state:'no_signal'}),2000)
    if(samples.length && samples.at(-1).ms >= row.ms) samples = []
    samples.push(row)
    while(samples[0].ms < row.ms-12000) samples.shift()
  } else samples = []
  view?.update(row)
  document.body.classList.toggle('motion',row.state==='motion')
  const recent = samples.filter(s=>row.ms-s.ms<=2000)
  const hz = recent.length>1 ? 1000*(recent.length-1)/(row.ms-recent[0].ms) : null
  text('#state',labels[row.state])
  text('#rate',hz?.toFixed(1) ?? '—')
  text('#signal',row.rssi ?? '—')
  text('#score',row.score?.toFixed(3) ?? '—')
  text('#threshold',row.threshold?.toFixed(3) ?? '—')
  text('#drops',row.drops ?? '—')
  text('#note',row.threshold ? 'Calibración lista. La onda representa cambios de señal, no una posición.' : 'Esperando una referencia estable del canal.')
  const hint = {
    setup:'Introduce tu WiFi en la terminal del Mac',
    calibrating:'Permanece quieto durante la calibración',
    offline:'Buscando el lector USB…', no_signal:'Esperando muestras CSI…'
  }[row.state]
  $('#message').hidden = !!view && !hint
  text('#message',view ? hint ?? '' : 'WebGL 2 no está disponible. Prueba con Chrome.')
  draw(row)
}

function connect(){
  const socket = new WebSocket(`ws://${location.host}/stream`)
  socket.onmessage = event => update(JSON.parse(event.data))
  socket.onclose = () => {
    update({state:'offline'})
    setTimeout(connect,1200)
  }
}
$('#science').onclick = () => {
  $('aside').hidden = !$('aside').hidden
  $('#science').setAttribute('aria-pressed',String(!$('aside').hidden))
}
$('#reset').onclick = () => view?.reset()
$('#cinema').onclick = () => document.body.classList.toggle('cinema')
$('#field').ondblclick = () => document.body.classList.remove('cinema')
$('#full').onclick = async () => {
  if(document.fullscreenElement) await document.exitFullscreen()
  else await document.documentElement.requestFullscreen()
}
document.addEventListener('keydown',event=>{
  if(event.ctrlKey || event.metaKey || event.altKey || event.repeat) return
  const target = {c:'#cinema',d:'#science',r:'#reset',f:'#full'}[event.key.toLowerCase()]
  if(target) $(target).click()
  if(event.key==='Escape') document.body.classList.remove('cinema')
})
connect()
