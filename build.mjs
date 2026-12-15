import {checkTree} from './src/tree.mjs'
import {readFileSync,writeFileSync} from 'node:fs'
import {inputs,outputs} from './src/catalog.mjs'
import {run,integers,fractions,nonnegative,checkShape} from './src/engine.mjs'
const read=file=>readFileSync(new URL(file,import.meta.url),'utf8')
const write=(file,text)=>writeFileSync(new URL(file,import.meta.url),text)
const initial=JSON.parse(read('world.json')),reference=JSON.parse(read('test/reference.json'))
if(!run(reference).ok) throw Error('基准配置有误')
const tree=JSON.parse(read('structure.json'))
const errors=[...checkShape(initial),...checkTree(tree)]
if(errors.length) throw Error(errors.join('\n'))
const encode=obj=>JSON.stringify(obj).replaceAll('<','\\u003c')
const lib=['src/catalog.mjs','src/engine.mjs','src/graph.mjs'].map(f=>read(f).replace(/^import .*$/gm,'').replace(/^export /gm,'')).join('\n')
const code=[lib,'const tree='+encode(tree),'const initial='+encode(initial)+',reference='+encode(reference),read('web/art.js'),read('web/app.js'),read('web/graph-view.js'),read('web/graph-ui.js')].join('\n')
write('index.html',read('web/template.html').replace('<!--GRAPH-->',()=>read('web/graph.html')).replace('/*STYLE*/',()=>read('web/style.css')+'\n'+read('web/graph.css')).replace('/*SCRIPT*/',()=>code))
const shape=properties=>({type:'object',additionalProperties:false,required:Object.keys(properties),properties})
const params={},laws={}
for(const [k,[label,u]] of Object.entries(inputs)){
  params[k]={description:label+' ['+u+']',type:integers.includes(k)?'integer':'number',
    ...(nonnegative.includes(k)?{minimum:0}:{exclusiveMinimum:0}),...(fractions.includes(k)?{maximum:1}:{})}
}
for(const [k,[label,u]] of Object.entries(outputs)){
  laws[k]={description:label+' ['+u+'] 基准 '+reference.laws[k],type:'string',minLength:1,maxLength:256}
}
write('world.schema.json',JSON.stringify({$schema:'http://json-schema.org/draft-07/schema#',...shape({version:{const:1},parameters:shape(params),laws:shape(laws)})},null,2)+'\n')
console.log('已生成 index.html 与 world.schema.json')
