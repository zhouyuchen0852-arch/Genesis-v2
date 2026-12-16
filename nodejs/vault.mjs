// node vault.mjs [world.json 或 genesis-atlas.json] [新目录]。已有目录不会被覆盖。
import {readFileSync,writeFileSync,mkdirSync} from 'node:fs'
import {resolve,join} from 'node:path'
import {run,checkShape} from './src/engine.mjs'
import {groups} from './src/catalog.mjs'
import {checkTree} from './src/tree.mjs'
import {createGraph,blankGraph,checkExtras,graphKinds} from './src/graph.mjs'
const load=path=>JSON.parse(readFileSync(path,'utf8'))
const tree=load(new URL('./structure.json',import.meta.url))
const data=load(process.argv[2]||new URL('./world.json',import.meta.url))
const archive=data?.format==='genesis-atlas-1'
const config=archive?data.world:data,extras=archive?data.graph:blankGraph()
const err=checkTree(tree)[0]||checkShape(config)[0]||checkExtras(extras,tree,config)
if(err)throw Error(err)
const graph=createGraph(tree,config,extras),report=run(config,load(new URL('./test/reference.json',import.meta.url)))
const out=resolve(process.argv[3]||'Genesis-Obsidian-'+Date.now())
const names=new Map(),folders={branch:'01 世界结构',model:'02 物理模型',input:'03 参数',law:'04 公式',note:'05 笔记'}
function clean(s){return s.replace(/[^\p{L}\p{N} ·（）_-]/gu,' ').replace(/\s+/g,' ').trim().slice(0,65)||'笔记'}
for(const n of graph.nodes.values()){
  const title=clean(n.name)+(n.unit?' · '+n.key:'')
  let unique=title,i=1
  while([...names.values()].some(x=>x.toLowerCase()===unique.toLowerCase()))unique=title+' '+(++i)
  names.set(n.id,unique)
}
mkdirSync(out)
for(const folder of new Set([...graph.nodes.values()].map(n=>folders[n.kind])))mkdirSync(join(out,folder))
function list(lines,label,edges,side){
  if(edges.length)lines.push('','## '+label,'',...edges.map(e=>'- [['+names.get(e[side])+']]'))
}
for(const n of graph.nodes.values()){
  const lines=['---','tags:','  - 创世录/'+graphKinds[n.kind],'---','','# '+names.get(n.id),'']
  if(n.id==='s:universe')lines.push('从下级结构开始探索。按 Ctrl/Cmd + G 查看全局关系图，在任一笔记中打开局部关系图可查看邻近节点。','','这是一次导出的物理模型快照。修改笔记只影响笔记库，计算与校验请在物理实验室中完成。')
  if(n.kind==='model')lines.push(groups[n.group].note)
  if(n.kind==='law')lines.push('~~~text',n.key+' = '+config.laws[n.key].replace(/[~\r\n]/g,' '),'~~~','')
  if(n.unit){
    const value=n.kind==='input'?config.parameters[n.key]:report.ok?report.values[n.key]:'暂停显示，配置有错误'
    lines.push('**'+(n.kind==='input'?'输入值':'计算值')+'**　'+value+' '+(n.unit==='1'?'（无量纲）':n.unit))
    for(const i of report.issues.filter(i=>i.key===n.key))lines.push('','> '+(i.level==='error'?'错误':'提醒')+'　'+i.message.replace(/[\r\n]/g,' '))
  }
  for(const [kind,up,down] of [['tree','上级结构','下级结构'],['member','所属模型','参数与公式'],['dep','直接依赖','直接影响'],['manual','手动关联来源','手动关联目标']]){
    list(lines,up,n.ins.filter(e=>e.kind===kind),'from')
    list(lines,down,n.outs.filter(e=>e.kind===kind),'to')
  }
  if(n.text)lines.push('','## 节点笔记','',...n.text.split('\n').map(s=>'    '+s))
  writeFileSync(join(out,folders[n.kind],names.get(n.id)+'.md'),lines.join('\n')+'\n',{flag:'wx'})
}
console.log('已生成 '+graph.nodes.size+' 篇笔记，'+graph.edges.length+' 条关系。目录 '+out)
