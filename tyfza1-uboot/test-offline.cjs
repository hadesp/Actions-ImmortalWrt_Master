const fs = require('node:fs'), c = require('node:crypto'), assert = require('node:assert/strict');
const html = fs.readFileSync('../verified/TYFZA1-offline.html','utf8');
const scripts=[...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m=>m[1]);
assert.equal(scripts.length,2);scripts.forEach(s=>new Function(s));
const body=fs.readFileSync('../verified/TYFZA1.unsigned');
const {privateKey,publicKey}=c.generateKeyPairSync('rsa',{modulusLength:2048});
const spki=publicKey.export({type:'spki',format:'der'}).toString('base64');
const example=new Function('crypto',scripts[0].replace(/const PUB='[^']+';/,"const PUB='"+spki+"';")+'\nreturn build;')(c.webcrypto);
const deployed=new Function('crypto',scripts[0]+'\nreturn build;')(c.webcrypto);
const pkg=new Uint8Array(Buffer.concat([body,c.sign('sha256',body,privateKey)]));
(async()=>{
for(const v of ['1.0.4','1.0.5']){
 const n='tianyi-tyfza1-v'+v, file=path=>new Uint8Array(fs.readFileSync(path));
 const stock=file('tools/release/stocks/'+n+'/stock-mtd0.bin'), expected=file('../verified/'+n+'.boot.bin');
 const out=await example(stock,pkg);
 assert.equal(out.version,v);assert.deepEqual(out.image,expected);
 assert((await example(expected,pkg)).unchanged);
 await assert.rejects(deployed(stock,pkg),/签名验证失败/);
 const corrupt=pkg.slice();corrupt[42]^=1;await assert.rejects(example(stock,corrupt));
 const bad=stock.slice();bad[262700]^=1;bad[1049132]^=1;await assert.rejects(example(bad,pkg));
 const g=stock.slice();g[1100]^=1;await assert.rejects(example(g,pkg));
 console.log('offline PASS',v,out.sha);
}
})().catch(e=>{console.error(e.message.slice(0,500));process.exitCode=1});
