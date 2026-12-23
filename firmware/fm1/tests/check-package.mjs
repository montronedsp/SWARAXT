// SPDX-License-Identifier: GPL-3.0-or-later
// Offline use of the exact 0.12.1 M-Flasher package reader. No transport.
import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
const root=process.env.FM_ROOT;
const m=await import(root+'/refs/mflasher/web/lib/formats.js');
const digest=b=>createHash("sha256").update(b).digest("hex");
const clouds=process.argv.includes("--clouds");
const variants={base:'91421',trace:'91422',redraw:'91423',service:'91424',retry:'91425',early:'91426',match:'91427',stage:'91428',bank:'91429',live:'91430',dly:'91431',modes:'91432',startup:'91433',rc:'91437','rc-trace':'91438'};
const profile=process.argv.includes('--schedule')?process.argv[process.argv.indexOf('--schedule')+1]:null;
const schedule=profile==='rc-trace'?'rc':profile;
if(profile!==null)assert.ok(clouds && Object.hasOwn(variants,profile));
const fx=clouds || process.argv.includes("--fx");
const instrument=fx || process.argv.includes("--instrument");
const factory=instrument || process.argv.includes("--factory");
const song=factory || process.argv.includes("--song");
const motion=song || process.argv.includes("--mod");
const fourth=motion || process.argv.includes('--classic-d');
const third=fourth || process.argv.includes('--classic-c');
const second=third || process.argv.includes('--classic-b');
const classic=second || process.argv.includes('--classic');
const dual=classic || process.argv.includes('--dual');
const dualBuild=profile?profile:clouds?'f10':fx?'f08':instrument?'f07r1':factory?'f06':song?'f05':motion?'f04':fourth?'f03d':third?'f03c':second?'f03b':classic?'f03':'f02';
const jobs=dual ? [[dualBuild+(process.argv.includes('--replay')?'-replay':''),'dinghy',profile?variants[profile]:clouds?'91419':fx?'91413':instrument?'91412':factory?'91410':song?'91409':motion?'91408':fourth?'91407':third?'91406':second?'91405':classic?'91404':'91403']] : process.argv.includes('--voice') ? [['f01d','dinghy','91402']] : [['dinghy','dinghy','990'],['felucca','felucca','900'],['bowzee','felucca','900'],['f01c','dinghy','91401'],['obervave',null,'9540']];
for(const [folder,base,id] of jobs){
 const where=root+'/out/'+folder+'/build/';
 const file=schedule==='rc'?where+'SWARA-XT-FM1-1.0.0-rc.4'+(profile==='rc-trace'?'-diagnostics':'')+'.fwsc':base?where+(schedule?(Number(id)>=91426?'SWARA-FM-F12-':'SWARA-FM-F11-')+schedule:clouds?'SWARA-FM-MIDI-F10':fx?'SWARA-FM-FX-F08':instrument?'SWARA-FM-INSTRUMENT-F07-R1':factory?'SWARA-FM-FACTORY-F06':song?'SWARA-FM-PATTERN-F05':motion?'SWARA-FM-MOD-F04':fourth?'SWARA-FM-CLASSIC-F03-D':third?'SWARA-FM-CLASSIC-F03-C':second?'SWARA-FM-CLASSIC-F03-B':classic?'SWARA-FM-CLASSIC-F03-A':dual?'SWARA-FM-DUAL-F02':folder==='f01d'?'SWARA-FM-SAW-F01-D':folder==='f01c'?'SWARA-FM-PLATFORM-TEST-F01-C':base)+'.fwsc':root+'/refs/obervave-4.0.fwsc';
 const raw=fs.readFileSync(file);
 function inspect(buf){
   const pkg=m.parsePackage(buf);
   assert.equal(pkg.identity,'FM-1_'+id);
   assert.equal(pkg.model,'FM-1');
   assert.deepEqual(Object.keys(pkg.files).sort(),['flash.bin','ota.bin']);
   const flash=m.packageFlash(pkg),ota=pkg.files['ota.bin'];
   assert.equal(ota.type,100);
   assert.equal(m.crc16(ota.data),ota.crc);
   assert.equal(flash.length,0x93000);
   assert.equal(ota.data.byteOffset+ota.data.length,pkg.image.length);
   assert.equal(m.BOOT_AREA,0x4000);
   assert.equal(m.appFilesStatus(flash,0x980f),m.AppStatus.OK);
   const entries=m.appTable(flash,0x980f);
   const app=entries.find(x=>x.name==='app.bin');
   assert.ok(app && app.addr===0x120 && app.attr===0x82);
   const bytes=Buffer.from(m.appRead(flash,m.BOOT_AREA,app.addr,app.len,0x980f));
   if(base){
      const built=fs.readFileSync(where+base+'.bin');
      assert.ok(bytes.subarray(0,built.length).equals(built));
      if(schedule==='live'||schedule==='dly'||schedule==='modes'||schedule==='startup'||schedule==='rc'){
        assert.ok(bytes.includes('SELECT SPEED') && !bytes.includes('Orig'));
      }
      if(schedule==='modes'||schedule==='startup'||schedule==='rc'){
        assert.ok(bytes.includes('HD / SEL for Legacy') && bytes.includes('Legacy / SEL for HD'));
      }
      if(schedule==='bank'||schedule==='live'||schedule==='dly'||schedule==='modes'||schedule==='startup'||schedule==='rc'){
        assert.ok(!bytes.includes('Pong Fun') && !bytes.includes('PONG FUN'));
        for(const title of ['Ibiza Bass','Sport Sub','Unwanted Truths','Vowel drone'])
          assert.ok(bytes.includes(title));
      }
      if(schedule==='rc'){
        assert.ok(bytes.includes('MontroneDSP 1.0.0-rc.4') && bytes.includes('Initialize User Library'));
        for(const str of ['ISR max ','End max ','Wet max ','OVERRUN','LOAD','WET LAG','WET CPU','WET ISR'])
          assert.ok(bytes.includes(str),str);
        for(const str of ['Post us','Valid job','Wet faults','Diagnostics build'])
          assert.equal(bytes.includes(str),profile==='rc-trace',str);
        for(const str of ['MontroneDSP','SWARA XT FM-1'])
          assert.ok(bytes.includes(Buffer.from(str,'utf16le')));
      }
      assert.ok(bytes.subarray(built.length).every(b=>b===255));
      assert.ok(Buffer.from(ota.data).equals(fs.readFileSync(where+'loader/ota.bin')));
      if(dual || folder==='f01c' || folder==='f01d'){
        assert.ok(bytes.includes(instrument?(schedule==='rc'?'Randomize':'SWARA XT  /  FM-1'):factory?'SWARA FM  /  FACTORY':song?'SWARA FM  /  PATTERN':motion?'SWARA FM  /  MOTION':classic?'SWARA FM  /  CLASSIC':dual?'SWARA FM  /  DUAL':folder==='f01d'?'SWARA FM  /  SAW':'SWARA FM PLATFORM TEST') && bytes.includes(pkg.identity));
        assert.equal(app.len,0x8dfbc);
        for(const x of entries.filter(x=>x.attr===0x82))assert.ok(x.addr+x.len<=flash.length-m.BOOT_AREA);
      }
   }
   return {id:pkg.identity,size:raw.length,sha256:digest(raw),flashCrc:pkg.files['flash.bin'].crc,otaCrc:ota.crc,
     otaBytes:ota.data.length,allowed:[m.BOOT_AREA,flash.length],sectorCount:(flash.length-m.BOOT_AREA)/m.SECTOR,
     appSlot:app.len,files:entries.map(x=>[x.name,x.addr,x.len])};
 }
 const result=inspect(raw);
 if(schedule==='rc'){
   const protocol=await import(root+'/refs/mflasher/web/lib/protocol.js');
   const name='SWARA XT FM-1';
   const input={name,state:'connected'};
   const output={name,state:'connected'};
   assert.equal(protocol.findPorts({inputs:new Map([[1,input]]),outputs:new Map([[2,output]])})[0].name,name);
 }
 if(dual || folder==='f01c' || folder==='f01d'){
   if(dual || folder==='f01d'){
     assert.equal(raw.length,612256);
     const old=fs.readFileSync(classic?root+'/recovery-f02/SWARA-FM-DUAL-F02.fwsc':dual?root+'/recovery-f01d/SWARA-FM-SAW-F01-D.fwsc':root+'/recovery-f01c/SWARA-FM-PLATFORM-TEST-F01-C.fwsc');
     assert.equal(digest(old),classic?'ab137242f82cfb9a606a1fa6b95b3b3198b090afb2f273f1cd44dbe60aecb31d':dual?'4a830b610e5856bb304a4fb89306693cc5598b95927a09a6034f39629e04607a':'48be9ca2fe7ed08f95b64d2a3b7448419abd54ee599c321bd996ebac44750da5');
     const c=m.parsePackage(old),d=m.parsePackage(raw);
     assert.deepEqual(c.files['ota.bin'].data,d.files['ota.bin'].data);
     const a=m.packageFlash(c),b=m.packageFlash(d);
     assert.deepEqual(a.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
     const changed=[];
     result[classic?'changedFromCleanF02':dual?'changedFromCleanD':'changedFromCleanC']=changed;
     for(let i=0;i<a.length;i+=m.SECTOR){
       if(!Buffer.from(a.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR))){
         assert.ok(i>=0x4000 && i+m.SECTOR<=0x93000);
         changed.push(i/m.SECTOR);
       }
     }
     assert.ok(changed.length>0 && changed.length<=143);
     if(clouds){
       if(schedule){
         const f10=fs.readFileSync(root+'/F10-review/SWARA-FM-MIDI-F10.fwsc');
         assert.equal(digest(f10),'32045902bb9d8603265faa2cb6d486fba77d0e953783b8bdda1b1ea7a86e2d2c');
         const oldPkg=m.parsePackage(f10),oldImage=m.packageFlash(oldPkg);
         assert.deepEqual(oldPkg.files['ota.bin'].data,d.files['ota.bin'].data);
         assert.deepEqual(oldImage.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
         result.changedFromCleanF10=[];
         for(let i=m.BOOT_AREA;i<b.length;i+=m.SECTOR)
           if(!Buffer.from(oldImage.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))
             result.changedFromCleanF10.push(i/m.SECTOR);
         assert.ok(result.changedFromCleanF10.length);
       }
       const prior=fs.readFileSync(root+'/F08-review/SWARA-FM-FX-F08.fwsc');
       assert.equal(digest(prior),'25002d485262f8983798c0b2fe31de9020f0a34c84112c65d80664721d8d7f30');
       const trial=m.parsePackage(prior),image=m.packageFlash(trial);
       assert.equal(trial.identity,'FM-1_91413');
       assert.deepEqual(trial.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(image.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       result.changedFromCleanF08=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(image.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanF08.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanF08.length);
       const f09=fs.readFileSync(root+'/F09-review/SWARA-FM-CLOUDS-F09.fwsc');
       assert.equal(digest(f09),'e508c503c7a2f85f7e7abbf02b034d2f3e07a1e1a9bfdd9e2b16a10270a4358f');
       const last=m.parsePackage(f09),prev=m.packageFlash(last);
       assert.equal(last.identity,'FM-1_91414');
       assert.deepEqual(last.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(prev.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       assert.deepEqual(prev.slice(0x93000),b.slice(0x93000));
       result.changedFromCleanF09=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(prev.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanF09.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanF09.length);
       const r1=fs.readFileSync(root+'/F09-R1-review/SWARA-FM-CLOUDS-F09-R1.fwsc');
       assert.equal(digest(r1),'982639b58082e58fcf7e89c4ec0929f74d1af126b6ec69acc16c81bdd4e42b87');
       const last1=m.parsePackage(r1),prev1=m.packageFlash(last1);
       assert.equal(last1.identity,'FM-1_91415');
       assert.deepEqual(last1.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(prev1.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       result.changedFromCleanR1=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(prev1.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanR1.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanR1.length);
       const r2=fs.readFileSync(root+'/F09-R2-review/SWARA-FM-CLOUDS-F09-R2.fwsc');
       assert.equal(digest(r2),'3a55cf1081c84197a0fd24f1d3f2c6b3a90248bc76ea46fea3d14121ed74a5cc');
       const last2=m.parsePackage(r2),prev2=m.packageFlash(last2);
       assert.equal(last2.identity,'FM-1_91416');
       assert.deepEqual(last2.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(prev2.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       result.changedFromCleanR2=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(prev2.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanR2.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanR2.length);
       const r3=fs.readFileSync(root+'/F09-R3-review/SWARA-FM-CLOUDS-F09-R3.fwsc');
       assert.equal(digest(r3),'dd5d35ff50697bba3eb2fdbe80995e03cd815cfadb28bc575ccfb77d2b188083');
       const last3=m.parsePackage(r3),prev3=m.packageFlash(last3);
       assert.equal(last3.identity,'FM-1_91417');
       assert.deepEqual(last3.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(prev3.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       result.changedFromCleanR3=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(prev3.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanR3.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanR3.length);
       const r4=fs.readFileSync(root+'/F09-R4-review/SWARA-FM-CLOUDS-F09-R4.fwsc');
       assert.equal(digest(r4),'485379fca1d0733a494a2ed9bf6f3360aac2511db1092b67ec218515002f53a0');
       const last4=m.parsePackage(r4),prev4=m.packageFlash(last4);
       assert.equal(last4.identity,'FM-1_91418');
       assert.deepEqual(last4.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(prev4.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       result.changedFromCleanR4=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(prev4.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanR4.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanR4.length);
     }
     if(fx){
       const prior=fs.readFileSync(root+'/F07-R1-review/SWARA-FM-INSTRUMENT-F07-R1.fwsc');
       assert.equal(digest(prior),'f6c1801833934a11257be180af85391ebd34775faf477426b830c605764b8fb1');
       const trial=m.parsePackage(prior),image=m.packageFlash(trial);
       assert.equal(trial.identity,'FM-1_91412');
       assert.deepEqual(trial.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(image.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       assert.deepEqual(image.slice(0x93000),b.slice(0x93000));
       result.changedFromCleanF07R1=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(image.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanF07R1.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanF07R1.length);
     }
     if(instrument){
       const prior=fs.readFileSync(root+'/F07-review/SWARA-FM-INSTRUMENT-F07.fwsc');
       assert.equal(digest(prior),'463e0851759797b673b5430b6767dc1db06c16b49cedd6c8a68cf7a3942c23b9');
       const trial=m.parsePackage(prior),image=m.packageFlash(trial);
       assert.equal(trial.identity,'FM-1_91411');
       assert.deepEqual(trial.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(image.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       assert.deepEqual(image.slice(0x93000),b.slice(0x93000));
       result.changedFromCleanF07=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(image.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanF07.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanF07.length);
     }
     if(instrument){
       const prior=fs.readFileSync(root+'/F06-review/SWARA-FM-FACTORY-F06.fwsc');
       assert.equal(digest(prior),'dc8f1faf55a0deb6ae567953abfa8ba899166326c29d7df58d19bd58cce85fc2');
       const trial=m.parsePackage(prior),image=m.packageFlash(trial);
       assert.equal(trial.identity,'FM-1_91410');
       assert.deepEqual(trial.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(image.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       assert.deepEqual(image.slice(0x93000),b.slice(0x93000));
       result.changedFromCleanF06=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(image.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanF06.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanF06.length);
     }
     if(factory){
       const prior=fs.readFileSync(root+'/F05-review/SWARA-FM-PATTERN-F05.fwsc');
       assert.equal(digest(prior),'907154c078fe60dda6ebc04292988464392b30d0ab7d5bcb5fc6dcf3944c1be5');
       const trial=m.parsePackage(prior),image=m.packageFlash(trial);
       assert.equal(trial.identity,'FM-1_91409');
       assert.deepEqual(trial.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(image.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       assert.deepEqual(image.slice(0x93000),b.slice(0x93000));
       result.changedFromCleanF05=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(image.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanF05.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanF05.length);
     }
     if(song){
       const prior=fs.readFileSync(root+'/F04-review/SWARA-FM-MOD-F04.fwsc');
       assert.equal(digest(prior),'6bb8a5b69b06217a9f00b7bf0d8d820aa70f5c21ce5c0a69dc1622d30d4330a7');
       const trial=m.parsePackage(prior),image=m.packageFlash(trial);
       assert.equal(trial.identity,'FM-1_91408');
       assert.deepEqual(trial.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(image.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       assert.deepEqual(image.slice(0x93000),b.slice(0x93000));
       result.changedFromCleanF04=[];
       for(let i=0x4000;i<0x93000;i+=m.SECTOR)
         if(!Buffer.from(image.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR)))result.changedFromCleanF04.push(i/m.SECTOR);
       assert.ok(result.changedFromCleanF04.length);
     }
     for(const revision of (motion?['A','B','C','D']:fourth?['A','B','C']:third?['A','B']:second?['A']:[])){
       const prior=fs.readFileSync(root+'/F03-'+revision+'-review/SWARA-FM-CLASSIC-F03-'+revision+'.fwsc');
       assert.equal(digest(prior),revision==='D'?'d898dd6aead79bfdf2377cef2b71bf6c975e25e9ea8e91abb74d6d463491cbc7':revision==='C'?'af63ab4e327991baaf2de7a292510dfcdd723618245aaeeab0d77ed48d2de367':revision==='B'?'78254ddfad7c94156312bc21133c48531129729d9f08dcc6620b204079ae01b7':'60e3de5a4ff27d7518e5b797d7bd3f319b721fa4a688add000962ef7e88853ac');
       const trial=m.parsePackage(prior),image=m.packageFlash(trial);
       assert.equal(trial.identity,revision==='D'?'FM-1_91407':revision==='C'?'FM-1_91406':revision==='B'?'FM-1_91405':'FM-1_91404');
       assert.deepEqual(trial.files['ota.bin'].data,d.files['ota.bin'].data);
       assert.deepEqual(image.slice(0,m.BOOT_AREA),b.slice(0,m.BOOT_AREA));
       const sectors=[];
       result['changedFromCleanF03'+revision]=sectors;
       for(let i=0;i<image.length;i+=m.SECTOR){
         if(!Buffer.from(image.slice(i,i+m.SECTOR)).equals(b.slice(i,i+m.SECTOR))){
           assert.ok(i>=m.BOOT_AREA && i+m.SECTOR<=0x93000);
           sectors.push(i/m.SECTOR);
         }
       }
       assert.ok(sectors.length>0 && sectors.length<=143);
     }
   }
   for(const at of [0,47,105,0x6000,raw.length-2]){
     const bad=Buffer.from(raw);bad[at]^=1;assert.throws(()=>inspect(bad));
   }
   assert.throws(()=>inspect(raw.subarray(0,raw.length-8)));
 }
 console.log(JSON.stringify({folder,...result}));
}
