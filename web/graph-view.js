// 在世界坐标中计算布局，视口只负责缩放与平移。局部视图与全图互不改写位置。
function createMapView(colors,actions){
  const canvas=$('network'),ctx=canvas.getContext('2d')
  const presets={
    universe:[0,0],spacetime:[-70,-220],sky:[-146,-14],expansion:[-416,158],
    web:[-234,-75],galaxy:[-289,-95],system:[-319,-140],origin:[-432,-194],satellite:[-243,-200],
    substance:[140,-10],particles:[233,-44],decay:[454,-159],nuclei:[226,-235],atoms:[443,102],
    molecules:[178,221],thermal:[-90,218],fields:[140,-101],nature:[-112,73],climate:[-206,91],
    geology:[-223,149],ecology:[-120,129],life:[9,85],cells:[-35,131],intelligence:[42,142],
    civilization:[3,-105],society:[92,-138],politics:[50,-175],culture:[-61,-100]
  }
  let nodes=[],edges=[],byId,selected,hover='',mode,errors,changed,pinned,focus=new Set()
  let width=0,height=0,scale=1,tx=0,ty=0,drag=null,frame=0,ticks=0
  const touches=new Map()
  let pinch,direction
  const pos=n=>[n.x*scale+tx,n.y*scale+ty]
  function arrange(graph,keep,scope,id,flags,pins,reset=true){
    mode=scope;selected=id;
    direction=scope==='local'&&['in','out'].includes($('depth').value)?$('depth').value:null
    errors=flags.errors;changed=flags.changed;pinned=pins
    hover='';$('graphTip').hidden=true
    const old=byId
    const defs=[...graph.nodes.values()].filter(n=>keep.has(n.id))
    const local=scope==='local', dense=defs.length>45
    nodes=defs.map((n,i)=>{
      const parent=n.ins.find(e=>e.kind==='member')?.from.slice(2)
      const a=i*2.399963,r=52+(i%4)*19
      let [ax,ay]=presets[parent||n.id.slice(2)]||[Math.cos(a)*365,Math.sin(a)*262]
      if(parent){ax+=Math.cos(a)*r;ay+=Math.sin(a)*r}
      if(local){
        const radius=n.id===id?0:100+Math.sqrt(i)*18
        ax=radius*Math.cos(a);ay=radius*Math.sin(a)
      }
      const saved=!local&&pins[n.id],prev=!reset&&old?.get(n.id)
      return {...n,ax,ay,x:saved?saved[0]:prev?prev.x:ax,y:saved?saved[1]:prev?prev.y:ay,
        vx:0,vy:0,fixed:!!saved||(local&&n.id===id),r:n.id==='s:universe'?12:n.kind==='model'?10:n.kind==='branch'?7:n.kind==='note'?7:Math.min(7,3.6+(n.ins.length+n.outs.length)*.36)}
    })
    byId=new Map(nodes.map(n=>[n.id,n]))
    edges=graph.edges.filter(e=>keep.has(e.from)&&keep.has(e.to)&&(!direction||e.kind==='dep')).map(e=>({...e,a:byId.get(e.from),b:byId.get(e.to)}))
    $('graphCount').textContent=nodes.length+' 节点 · '+edges.length+' 连线'
    if(direction){
      // 有向追踪按最短引用距离分列。展开不参与数值运算的关联时，仍使用弹簧布局。
      const layers=[[byId.get(id)]],used=new Set([id])
      for(const layer of layers){
        const next=[]
        for(const n of layer)for(const edge of direction==='in'?n.ins:n.outs){
          const key=direction==='in'?edge.from:edge.to
          if(edge.kind==='dep'&&!used.has(key)&&byId.has(key)){used.add(key);next.push(byId.get(key))}
        }
        if(next.length)layers.push(next)
      }
      layers.forEach((layer,col)=>layer.forEach((n,row)=>{
        n.x=(direction==='out'?1:-1)*col*220
        n.y=(row-(layer.length-1)/2)*88
        n.fixed=true
      }))
    }
    if(reset){
      resize()
      for(let i=0;i<(dense?92:126);i++)step()
      fit()
    }
    tick(reset?20:32)
  }
  function step(){
    if(direction)return
    const sparse=nodes.length<46
    for(let i=0;i<nodes.length;i++){
      const a=nodes[i]
      for(let j=0;j<i;j++){
        const b=nodes[j],dx=a.x-b.x||.1,dy=a.y-b.y||.1,d2=dx*dx+dy*dy
        if(d2>72000)continue
        const d=Math.sqrt(d2),min=(sparse?63:38)+(a.r+b.r)*.55
        const force=(Math.min(12,(sparse?4900:1650)/(d2+60))+.22*Math.max(0,min-d))/d
        a.vx+=dx*force;a.vy+=dy*force;b.vx-=dx*force;b.vy-=dy*force
      }
    }
    for(const {a,b,kind} of edges){
      const dx=a.x-b.x,dy=a.y-b.y,d=Math.hypot(dx,dy)||1
      const cross=kind==='manual'||(kind==='dep'&&a.group!==b.group)
      const spring=cross?.004:kind==='member'?.052:kind==='tree'?.03:.041
      const rest=sparse?116:kind==='tree'?89:kind==='dep'?62:80
      const f=spring*(d-rest)/d
      a.vx-=dx*f;a.vy-=dy*f;b.vx+=dx*f;b.vy+=dy*f
    }
    for(const n of nodes){
      if(n.fixed||n===drag?.node){n.vx=0;n.vy=0;continue}
      const pull=n.id==='s:universe'?.6:n.kind==='model'?.19:n.kind==='branch'?.105:.024
      n.vx=(n.vx+(n.ax-n.x)*pull)*.63;n.vy=(n.vy+(n.ay-n.y)*pull)*.63
      n.x+=n.vx;n.y+=n.vy
    }
  }
  function tick(count=1){
    ticks=Math.max(count,ticks)
    if(frame)return
    frame=requestAnimationFrame(function draw(){
      frame=0
      if(!canvas.clientWidth){ticks=0;return}
      if(ticks>1)step()
      render()
      if(--ticks>0)frame=requestAnimationFrame(draw)
    })
  }
  function resize(){
    width=canvas.clientWidth;height=canvas.clientHeight
    const dpr=Math.min(2,devicePixelRatio||1)
    canvas.width=width*dpr;canvas.height=height*dpr
    ctx.setTransform(dpr,0,0,dpr,0,0)
  }
  function fit(){
    if(!nodes.length||!width)return
    const xs=nodes.map(n=>n.x),ys=nodes.map(n=>n.y)
    const x=Math.min(...xs),y=Math.min(...ys),w=Math.max(...xs)-x,h=Math.max(...ys)-y
    const mobile=width<600
    scale=Math.min(1.65,(width-(mobile?(mode==='local'?110:80):142))/Math.max(w,1),(height-(mobile?147:155))/Math.max(h,1))
    tx=(width-(mobile?20:0))/2-(x+w/2)*scale;ty=height/2-(y+h/2)*scale+7;tick()
  }
  function center(id){
    const n=byId.get(id)
    if(!n)return
    tx=width/2-n.x*scale;ty=height/2-n.y*scale;tick()
  }
  function zoom(r,x=width/2,y=height/2){
    const next=Math.max(.045,Math.min(6,scale*r))
    tx=x-(x-tx)*next/scale;ty=y-(y-ty)*next/scale;scale=next;tick()
  }
  function line(a,b,color,thickness,dashed,arrow){
    const [x,y]=pos(a),[u,v]=pos(b),angle=Math.atan2(v-y,u-x)
    ctx.strokeStyle=ctx.fillStyle=color;ctx.lineWidth=thickness
    ctx.setLineDash(dashed?[5,5]:[])
    ctx.beginPath()
    if(a===b)ctx.arc(x+10,y-10,12,0,Math.PI*2)
    else{ctx.moveTo(x,y);ctx.lineTo(u,v)}
    ctx.stroke();ctx.setLineDash([])
    if(arrow&&a!==b){
      ctx.save();ctx.translate(u,v);ctx.rotate(angle)
      const end=-radius(b)-3
      ctx.beginPath();ctx.moveTo(end,0);ctx.lineTo(end-6,-3);ctx.lineTo(end-6,3);ctx.fill();ctx.restore()
    }
  }
  function radius(n){
    const main=n.kind==='model'||n.kind==='branch'
    return Math.max(main?5:3,n.r*Math.max(.62,Math.min(1.4,scale**.53)))+(n.id===selected?2:0)
  }
  function render(){
    ctx.clearRect(0,0,width,height)
    ctx.fillStyle='#213047'
    for(let x=tx%29;x<width;x+=29)for(let y=ty%29;y<height;y+=29)ctx.fillRect(x,y,1.15,1.15)
    const target=hover||selected
    const spotlight=hover||mode!=='local'&&target!=='s:universe'
    focus=new Set([target])
    for(const {from,to} of edges){
      if(from===target)focus.add(to)
      if(to===target)focus.add(from)
    }
    const hot=e=>e.from===target||e.to===target
    for(const e of edges){
      if(hot(e))continue
      const dep=e.kind==='dep',manual=e.kind==='manual'
      ctx.globalAlpha=spotlight?.36:1
      line(e.a,e.b,manual?'#e69abf':dep?(direction?'#68b1c7':'#41768c99'):e.kind==='tree'?'#6b7e9cbd':'#5065818c',dep?1:.95,manual,dep&&(scale>1.15||mode==='local'))
    }
    ctx.globalAlpha=1
    for(const e of edges.filter(hot)){
      const dep=e.kind==='dep'
      line(e.a,e.b,dep?'#73e3da':e.kind==='manual'?'#ff9ac4':'#9db2d1',1.55,e.kind==='manual',dep)
    }
    function priority(n){
      return n.id===target?100:n.id===selected?95:errors.has(n.id)?84:n.id==='s:universe'?73:n.kind==='model'?63:focus.has(n.id)?53:n.kind==='note'?50:n.kind==='branch'?40:changed.has(n.id)?36:n.outs.length+n.ins.length
    }
    const sorted=[...nodes].sort((a,b)=>priority(b)-priority(a)),boxes=[]
    for(const n of [...sorted].reverse()){
      const [x,y]=pos(n),r=radius(n),color=errors.has(n.id)?'#ff786d':colors[n.kind]
      const bright=focus.has(n.id)||n.id===selected||errors.has(n.id)||changed.has(n.id)
      ctx.globalAlpha=spotlight&&!bright?.46:1
      const circle=(rr)=>{ctx.beginPath();ctx.arc(x,y,rr,0,Math.PI*2)}
      if(n.kind==='model'||n.id===selected||n.id===target||errors.has(n.id)){
        const g=ctx.createRadialGradient(x,y,0,x,y,r*3.4)
        g.addColorStop(0,color+'60');g.addColorStop(1,color+'00')
        ctx.fillStyle=g;circle(r*3.4);ctx.fill()
      }
      if(n.id===selected||n.id===hover||errors.has(n.id)||changed.has(n.id)){
        ctx.lineWidth=1.4;ctx.strokeStyle=changed.has(n.id)&&!errors.has(n.id)?'#ffe29c':color
        circle(r+4);ctx.stroke()
      }
      ctx.fillStyle=color;circle(r);ctx.fill()
      if(n.fixed&&mode!=='local'){ctx.fillStyle='#172338';circle(2);ctx.fill()}
      boxes.push([x-r-1,y-r-1,x+r+1,y+r+1])
    }
    const mobile=width<600
    ctx.textAlign='center';ctx.textBaseline='middle';ctx.lineJoin='round'
    for(const n of sorted){
      const [x,y]=pos(n),r=radius(n),big=['model','branch','note'].includes(n.kind)
      const emphasized=focus.has(n.id)||n.id===selected||errors.has(n.id)
      if(!big&&!emphasized&&!changed.has(n.id)&&scale<(mobile?.52:.64))continue
      const full=big||emphasized||scale>=1.16||mode==='local'
      let label=full?n.name:n.key
      if(label.length>13)label=label.slice(0,12)+'…'
      const font=n.id===target?15:n.kind==='model'?13:big||full?12:11
      ctx.font=(big||n.id===target?'600 ':'')+(font-(mobile?1:0))+'px '+(full?'system-ui, sans-serif':'monospace')
      const w=ctx.measureText(label).width/2+3
      const offsets=[[0,r+15],[0,-r-15],[r+w+4,0],[-r-w-4,0]]
      for(const [ox,oy] of offsets){
        const X=x+ox,Y=y+oy
        if(X-w<2||X+w>width-2||Y<10||Y>height-10)continue
        if(n.id!==target&&boxes.some(([a,b,c,d])=>X+w>a&&X-w<c&&Y+8>b&&Y-8<d))continue
        ctx.globalAlpha=spotlight&&!emphasized?.48:1
        ctx.strokeStyle='#0d1624';ctx.lineWidth=4;ctx.strokeText(label,X,Y)
        ctx.fillStyle=emphasized?'#f3faff':big?'#cedbec':'#98afc6';ctx.fillText(label,X,Y)
        boxes.push([X-w,Y-8,X+w,Y+8]);break
      }
    }
    ctx.globalAlpha=1
  }
  function hit(x,y){
    let closest,dist=Infinity
    for(const n of nodes){
      const [u,v]=pos(n),d=Math.hypot(x-u,y-v)
      if(d<dist&&d<radius(n)+8){closest=n;dist=d}
    }
    return closest
  }
  function point(e){
    const rect=canvas.getBoundingClientRect()
    return [e.clientX-rect.left,e.clientY-rect.top]
  }
  function cursor(n,x,y){
    const tip=$('graphTip')
    hover=n?.id||'';tip.hidden=!n
    canvas.style.cursor=n?'pointer':'grab'
    if(n){
      tip.textContent=actions.tooltip(n)
      tip.style.left=Math.max(5,Math.min(width-tip.offsetWidth-6,x+16))+'px'
      tip.style.top=Math.max(6,y-tip.offsetHeight-14)+'px'
    }
    tick()
  }
  canvas.onpointerdown=e=>{
    if(e.button!==0)return
    const [x,y]=point(e)
    canvas.setPointerCapture(e.pointerId);touches.set(e.pointerId,[x,y])
    cursor(null);canvas.style.cursor='grabbing'
    if(touches.size>1){drag=null;pinch=null;return}
    drag={x,y,tx,ty,node:hit(x,y),moved:false}
  }
  canvas.onpointermove=e=>{
    const [x,y]=point(e)
    if(touches.has(e.pointerId))touches.set(e.pointerId,[x,y])
    if(touches.size>1){
      const [[a,b],[c,d]]=touches.values()
      const dist=Math.hypot(a-c,b-d)
      if(pinch&&dist>0)zoom(dist/pinch,(a+c)/2,(b+d)/2)
      pinch=dist;return
    }
    if(!drag){if(e.pointerType!=='touch')cursor(hit(x,y),x,y);return}
    const dx=x-drag.x,dy=y-drag.y,n=drag.node
    if(!drag.moved&&Math.hypot(dx,dy)<4)return
    drag.moved=true
    if(n){
      n.x=(x-tx)/scale;n.y=(y-ty)/scale;n.fixed=true
      tick(24)
    }else{tx=drag.tx+dx;ty=drag.ty+dy;tick()}
  }
  let lastClick={}
  function release(e){
    touches.delete(e.pointerId)
    const last=drag
    drag=null;canvas.style.cursor='grab'
    if(!last?.node)return
    const n=last.node
    if(last.moved){
      if(mode!=='local')actions.pin(n.id,[n.x,n.y])
    }else if(e.type==='pointerup'){
      const now=performance.now()
      const twice=lastClick.id===n.id&&now-lastClick.t<370
      lastClick={id:n.id,t:twice?0:now}
      actions.pick(n.id,twice)
    }
  }
  canvas.onpointerup=canvas.onpointercancel=release
  canvas.onpointerleave=()=>{if(!drag)cursor(null)}
  canvas.onwheel=e=>{e.preventDefault();cursor(null);zoom(Math.exp(-e.deltaY*.0015),...point(e))} 
  $('fit').onclick=fit
  $('zoomIn').onclick=()=>zoom(1.28)
  $('zoomOut').onclick=()=>zoom(1/1.28)
  new ResizeObserver(()=>{if(canvas.clientWidth){resize();fit()}}).observe(canvas)
  return {arrange,center,fit,select(id){selected=id;hover='';$('graphTip').hidden=true;tick()}}
}
