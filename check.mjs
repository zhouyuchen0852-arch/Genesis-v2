import {checkTree} from './src/tree.mjs'
import {readFileSync} from 'node:fs'
import {run} from './src/engine.mjs'
import {groups} from './src/catalog.mjs'

const args=process.argv.slice(2)
const path=args.find(a=>!a.startsWith('--')) || new URL('./world.json',import.meta.url)
const read=file=>JSON.parse(readFileSync(file,'utf8'))
try{
  const problems=checkTree(read(new URL('./structure.json',import.meta.url)))
  const report=run(read(path),read(new URL('./test/reference.json',import.meta.url)))
  for(const message of problems) report.issues.push({key:'structure',level:'error',message})
  if(problems.length)report.ok=false
  if(args.includes('--json')) console.log(JSON.stringify(report,null,2))
  else{
    for(const i of report.issues) console.error(i.level==='error'?'错误':'提醒',i.key,i.message)
    if(report.ok) for(const g of Object.values(groups)){
      console.log('\n'+g.title)
      for(const [key,[name,u]] of Object.entries(g.outputs)){
        console.log('  '+key.padEnd(12)+name+'  '+Number(report.values[key].toPrecision(9))+' '+(u==='1'?'':u))
      }
    }
    console.log(report.ok?'\n检查通过，共计算 '+Object.keys(report.values).length+' 条公式。':'\n未通过检查，请先修复上述错误。')
  }
  if(!report.ok || (args.includes('--strict')&&report.issues.length)) process.exitCode=1
}catch(err){
  const message='读取配置失败，'+err.message
  console.error(args.includes('--json')?JSON.stringify({ok:false,issues:[{key:'config',level:'error',message}]}):message)
  process.exitCode=2
}
