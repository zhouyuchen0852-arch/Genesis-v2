// 只提供生成后的单个 HTML 文件。不会共享项目目录。
import {createServer} from 'node:http'
import {readFileSync} from 'node:fs'
const port=Number(process.env.PORT||3000)
const server=createServer((req,res)=>{
  if(!['GET','HEAD'].includes(req.method)|| !['/','/index.html'].includes(req.url)){
    res.writeHead(404).end()
    return
  }
  try{
    const html=readFileSync(new URL('./index.html',import.meta.url))
    res.writeHead(200,{'Content-Type':'text/html; charset=utf-8','Cache-Control':'no-store'})
    res.end(html)
  }catch{
    res.writeHead(500).end('Run node build.mjs first.')
  }
})
server.on('error',err=>{
  console.error(err.code==='EADDRINUSE'?'端口已被占用，请设置 PORT 环境变量后重试。':err.message)
  process.exitCode=1
})
server.listen(port,'127.0.0.1',()=>console.log('物理法则实验室 http://127.0.0.1:'+server.address().port+'/  按 Ctrl+C 停止'))
