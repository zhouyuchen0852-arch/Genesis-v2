import {groups,inputs,outputs} from './catalog.mjs'
import {tokenize} from './engine.mjs'

export const graphKinds={branch:'结构',model:'模型',input:'参数',law:'公式',note:'笔记'}
export function blankGraph(){return {notes:{},links:[],pins:{}}}

// 使用命名空间隔离同名的结构节点、物理符号和个人笔记。
export function createGraph(tree,config,extras=blankGraph()){
  const nodes=new Map(),edges=[]
  const link=(from,to,kind)=>edges.push({from,to,kind})
  for(const [key,branch] of Object.entries(tree)){
    const id='s:'+key
    nodes.set(id,{id,key,name:branch.name,kind:branch.model?'model':'branch',group:branch.model})
    if(branch.parent)link('s:'+branch.parent,id,'tree')
    if(!branch.model)continue
    const g=groups[branch.model]
    for(const [k,[name,unit]] of Object.entries({...g.inputs,...g.outputs})){
      const v='v:'+k
      nodes.set(v,{id:v,key:k,name,unit,group:branch.model,kind:Object.hasOwn(inputs,k)?'input':'law'})
      link(id,v,'member')
    }
  }
  // 与求值器共用分词。即使输入无效导致计算提前停止，也能显示公式中已知的引用。
  for(const [k,expression] of Object.entries(config.laws)){
    const tokens=tokenize(expression)
    const refs=tokens.filter((t,i)=>tokens[i+1]!=='(' && (Object.hasOwn(inputs,t)||Object.hasOwn(outputs,t)))
    for(const ref of new Set(refs))link('v:'+ref,'v:'+k,'dep')
  }
  for(const [id,n] of Object.entries(extras.notes)){
    if(id.startsWith('n:')) nodes.set(id,{id,key:id.slice(2),kind:'note',name:n.title})
  }
  for(const [a,b] of extras.links)link(a,b,'manual')
  for(const n of nodes.values()){
    n.text=extras.notes[n.id]?.text||''
    n.ins=[];n.outs=[]
  }
  for(const edge of edges){
    nodes.get(edge.from).outs.push(edge)
    nodes.get(edge.to).ins.push(edge)
  }
  return {nodes,edges}
}

export function checkExtras(data,tree,config){
  const dict=x=>x&&typeof x==='object'&&!Array.isArray(x)
  if(!dict(data)||!dict(data.notes)||!Array.isArray(data.links)||!dict(data.pins))return '缺少笔记、连线或位置数据'
  const known=new Set(createGraph(tree,config).nodes.keys())
  for(const [id,note] of Object.entries(data.notes)){
    const custom=/^n:[a-z0-9-]{1,50}$/.test(id)
    if(!custom&&!known.has(id))return '笔记对应的节点不存在'
    if(!dict(note)||typeof note.text!=='string'||note.text.length>4000)return '笔记正文格式不正确或过长'
    if(custom&&(typeof note.title!=='string'||!note.title.trim()||note.title.length>50))return '笔记标题不正确'
    known.add(id)
  }
  if(known.size>400||data.links.length>1500)return '超出本地图谱规模上限'
  const used=new Set()
  for(const pair of data.links){
    if(!Array.isArray(pair)||pair.length!==2||!pair.every(id=>known.has(id))||pair[0]===pair[1])return '关联不存在或指向自身'
    const key=[...pair].sort().join('/')
    if(used.has(key))return '关联重复'
    used.add(key)
  }
  for(const [id,xy] of Object.entries(data.pins)){
    if(!known.has(id)||!Array.isArray(xy)||xy.length!==2||!xy.every(x=>Number.isFinite(x)&&Math.abs(x)<=1e5))return '固定位置无效'
  }
  return ''
}

export function neighborhood(graph,start,depth=1,direction='both'){
  const seen=new Set([start])
  let queue=[start]
  for(let i=0;i<depth&&queue.length;i++){
    const next=[]
    for(const id of queue){
      const n=graph.nodes.get(id)
      if(!n)continue
      const visit=(edge,adj)=>{
        if(direction!=='both'&&edge.kind!=='dep')return
        if(!seen.has(adj)){seen.add(adj);next.push(adj)}
      }
      if(direction!=='out')for(const e of n.ins)visit(e,e.from)
      if(direction!=='in')for(const e of n.outs)visit(e,e.to)
    }
    queue=next
  }
  return seen
}
