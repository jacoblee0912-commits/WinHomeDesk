const fs=require('fs'),vm=require('vm'),assert=require('assert');
const scope={window:{}};vm.runInNewContext(fs.readFileSync('dist/content.js','utf8'),scope);
vm.runInNewContext(fs.readFileSync('dist/prompts.js','utf8'),scope);
const pages=scope.window.MANUAL,diags=scope.window.DIAGNOSTICS;
const ids=new Set(pages.map(p=>p.id)),dids=new Set(diags.map(d=>d.id));
assert.equal(ids.size,pages.length);assert.equal(dids.size,diags.length);
for(const p of pages){assert(p.title&&p.summary&&p.group&&p.html);for(const m of p.html.matchAll(/href="#([^"]+)"/g))assert(ids.has(m[1]),p.id+' -> '+m[1]);}
for(const d of diags){if(d.link)assert(ids.has(d.link));for(const choice of d.choices||[])assert(dids.has(choice[1]));assert(d.steps||d.choices);}
for(const file of ['app.js','content.js','prompts.js'])new vm.Script(fs.readFileSync('dist/'+file,'utf8'));
assert(pages.find(p=>p.id==='service').html.includes('%ProgramData%\\WinHomeDeskService'));
assert(pages.find(p=>p.id==='rdg').html.includes('별도의 ‘RDG 파일 합치기’ 버튼은 0.4.6에서 제거'));
const forbidden=[/PrivateKey\s*=\s*[A-Za-z0-9+/]{20}/,/password\s*[:=]\s*[^\s<]{10}/i];
for(const file of fs.readdirSync('dist')){const data=fs.readFileSync('dist/'+file,'utf8');for(const pattern of forbidden)assert(!pattern.test(data),'unexpected credential-like data in '+file);}
console.log(`PASS ${pages.length} articles, ${new Set(pages.map(p=>p.group)).size} categories, ${diags.length} diagnosis nodes, internal links, syntax and credential-pattern audit.`);

assert(pages.find(p=>p.id==='replace').html.includes('SESSION replace=on'));
assert(diags.find(d=>d.id==='occupied').link==='replace');
assert(scope.window.AI_RECIPES.some(r=>r[0]==='replace'));
assert.equal(scope.window.AI_PROMPTS.length,23);assert(fs.existsSync("dist/AI_AGENT_GUIDE.md"));
