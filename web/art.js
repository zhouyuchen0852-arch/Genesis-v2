// 程序生成的示意图。行星海岸线由固定种子的噪声生成，不作为计算数据。
function drawArt(id){
  const canvas=document.querySelector('#art'),ctx=canvas.getContext('2d')
  let seed=128
  function rand(){seed=(1664525*seed+1013904223)>>>0; return seed/4294967296}
  ctx.clearRect(0,0,940,420)
  for(let i=0;i<450;i++){
    ctx.fillStyle='rgba(191,229,255,'+(rand()*.7+.1)+')'
    const size=rand()**5*3+.6
    ctx.fillRect(940*rand(),420*rand(),size,size)
  }
  ctx.save()
  ctx.translate(570,210)
  const glow=(x,y,r,color)=>{
    const g=ctx.createRadialGradient(x,y,0,x,y,r)
    g.addColorStop(0,color);g.addColorStop(1,'#156caa00')
    ctx.fillStyle=g;ctx.fillRect(x-r,y-r,2*r,2*r)
  }
  const dot=(x,y,r,c)=>{
    ctx.beginPath();ctx.arc(x,y,r,0,Math.PI*2);ctx.fillStyle=c;ctx.fill()
  }
  function ring(rx,ry,angle=0,color='#81d7e488',start=0,end=2*Math.PI){
    ctx.beginPath();ctx.ellipse(0,0,rx,ry,angle,start,end)
    ctx.strokeStyle=color;ctx.lineWidth=1.4;ctx.stroke()
  }
  glow(0,0,326,'#288babb5')
  if(id==='planet'){
    ring(336,110,-.31);ring(435,161,-.31,'#75c9e044')
    ctx.setLineDash([3,9]);ring(253,202,-.31,'#81d7e46b');ctx.setLineDash([])
    const lut=Float32Array.from({length:65536},rand)
    function noise(x,y){
      const a=Math.floor(x),b=Math.floor(y)
      let u=x-a,w=y-b
      u=u*u*(3-2*u);w=w*w*(3-2*w)
      const i=(a&255)+((b&255)<<8)
      return (lut[i]*(1-u)+lut[(i+1)&65535]*u)*(1-w)+(lut[(i+256)&65535]*(1-u)+lut[(i+257)&65535]*u)*w
    }
    const side=384,r=156,img=ctx.createImageData(side,side)
    for(let j=0;j<side;j++) for(let i=0;i<side;i++){
      const x=(i-side/2)/r,y=(j-side/2)/r,s=x*x+y*y,offset=(j*side+i)*4
      let rgb,opacity=1
      if(s>1){rgb=[80,192,255];opacity=.66*Math.exp(-(s-1)*16)}
      else{
        const z=Math.sqrt(1-s),u=3.8*x+z*1.4+14,w=3*y+z*2+16
        let land=0,cloud=0
        for(let f=1;f<=128;f*=2){
          land+=(noise(f*u,f*w)-.5)/f**.72
          cloud+=(noise(f*w*2,f*(u*.7+noise(w,u)*.6))-.5)/f**.57
        }
        const l=Math.max(0,-.86*x-.49*y+.22*z)
        const haze=(1-z)**3,sky=Math.min(1,Math.max(0,(cloud-.13)*2.4))
        const color=land>.12?[46+land*80,116+land*50,104-land*36]:[8,62+45*land,118+65*land]
        const rough=.78+rand()*.33
        rgb=color.map((v,k)=> (v*rough*(1-sky)+sky*246)*(.08+1.3*l)+[4,10,20][k]+[72,175,238][k]*haze*(.32+l))
      }
      img.data.set([...rgb,255*opacity],offset)
    }
    const layer=document.createElement('canvas');layer.width=layer.height=side
    layer.getContext('2d').putImageData(img,0,0);ctx.drawImage(layer,-side/2,-side/2)
    ring(336,110,-.31,'#9edce58c',0,Math.PI)
    dot(-309,134,6,'#affff3');glow(-309,134,27,'#6effebb0')
  }else if(id==='cosmos'){
    ctx.scale(1,.65);ctx.rotate(-.32)
    for(let i=0;i<10500;i++){
      const r=rand()**1.2*325,t=r/69+Math.PI*(i%2)+(rand()-.5)*(1.4+rand()**3*5)
      dot(r*Math.cos(t),r*Math.sin(t),rand()**3*2.8+.4,i%3?'#9cddf388':'#ffe1b988')
    }
    glow(0,0,128,'#fff4c2');glow(0,0,36,'#ffffff')
  }else if(id==='space'){
    for(let i=0;i<18;i++)ring(22+18*i,13+10*i,-i*.09,'#94dcf37a')
    dot(0,0,25,'#040d19');glow(-20,-20,37,'#f6ffff')
  }else{
    for(let i=0;i<3;i++){
      const t=i*Math.PI/3-.28
      ring(236,81,t)
      dot(236*Math.cos(t),236*Math.sin(t),8,'#98efda')
    }
    for(let i=0;i<20;i++){
      const x=(rand()-.5)*70,y=(rand()-.5)*70
      dot(x,y,17,i%2?'#65c6d9':'#ffba7e');glow(x-6,y-6,16,'#ffffffcc')
    }
    if(id==='heat') glow(0,0,195,'#ff8547df')
  }
  ctx.restore()
}
