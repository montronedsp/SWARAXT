// SPDX-License-Identifier: GPL-3.0-or-later
const fs=require('node:fs'),assert=require('node:assert/strict');
const html=fs.readFileSync(process.argv[2],'utf8');
new Function(html.match(/<script>([\s\S]+)<\/script>/)[1]);
const api=new WebAssembly.Instance(new WebAssembly.Module(Buffer.from(html.match(/atob\("([^"]+)"/)[1],'base64'))).exports;
api.reset(0);assert.equal(api.page(),0);
for(let y=0;y<240;y+=16)process.stdout.write(Buffer.from(api.memory.buffer,api.render(y),7680));
api.button(1);assert.equal(api.page(),1);api.button(5);assert.equal(api.page(),13);api.wheel(2,1);assert.equal(api.page(),14);
