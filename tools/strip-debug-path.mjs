// Release packaging only: remove the local PDB path without changing executable sections.
import fs from 'node:fs/promises';import path from 'node:path';import crypto from 'node:crypto';
const [input,output]=process.argv.slice(2);if(!input||!output)throw Error('Usage: node tools/strip-debug-path.mjs input.dll output.dll');
const before=await fs.readFile(input),after=Buffer.from(before),start=after.indexOf(Buffer.from('RSDS'));
if(start<0)throw Error('CodeView record missing');const at=start+24,end=after.indexOf(0,at),name=after.toString('utf8',at,end),clean=path.win32.basename(name);
if(!clean.endsWith('.pdb')||clean.length>end-at)throw Error('Unexpected debug filename');after.fill(0,at,end);after.write(clean,at,'utf8');
const hash=b=>crypto.createHash('sha256').update(b).digest('hex'),pe=before.readUInt32LE(0x3c),count=before.readUInt16LE(pe+6),table=pe+24+before.readUInt16LE(pe+20);
for(let i=0;i<count;i++){const p=table+i*40;if(before.readUInt32LE(p+36)&0x20000000){const size=before.readUInt32LE(p+16),offset=before.readUInt32LE(p+20);if(hash(before.subarray(offset,offset+size))!==hash(after.subarray(offset,offset+size)))throw Error('Executable bytes changed');}}
await fs.writeFile(output,after);console.log(hash(after));
