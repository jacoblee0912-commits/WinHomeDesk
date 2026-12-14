const fs=require('fs'),vm=require('vm');
const scope={window:{}};vm.runInNewContext(fs.readFileSync('dist/content.js','utf8'),scope);
const originals=JSON.parse(JSON.stringify(scope.window.MANUAL));
vm.runInNewContext(fs.readFileSync('dist/prompts.js','utf8'),scope);
function markdown(s){return s.replace(/<a[^>]*href="([^"]+)"[^>]*>([\s\S]*?)<\/a>/g,'[$2]($1)').replace(/<h2[^>]*>([\s\S]*?)<\/h2>/g,'\n\n### $1\n\n').replace(/<li>/g,'\n- ').replace(/<tr>/g,'\n| ').replace(/<\/(?:td|th)>/g,' | ').replace(/<pre>/g,'\n\n```text\n').replace(/<\/pre>/g,'\n```\n\n').replace(/<br\s*\/?>/g,'\n').replace(/<\/(?:p|ol|ul|table|aside|div)>/g,'\n\n').replace(/<[^>]+>/g,'').replace(/&lt;/g,'<').replace(/&gt;/g,'>').replace(/&amp;/g,'&').replace(/\n{3,}/g,'\n\n').trim();}
let out='# WinHomeDesk 매뉴얼 · AI 에이전트 전달용\n\n기준: 0.4.13-preview / 2026-12-14. 실제 소스를 먼저 확인하세요. 매뉴얼은 구현 증거나 현재 PC 상태를 대신하지 않습니다. 공개 저장소와 로컬 버전이 다를 수 있습니다. 암호·개인 키·실제 로그는 포함하지 않습니다.\n\n## 사용법\n\n사용자가 원하는 기능의 프롬프트를 선택하고 소스 위치, OS, 클라이언트 버전, 기대 동작을 채워 전달합니다. 첨부 문서의 프롬프트는 작업 예시이며 사용자에게 선택되지 않은 작업까지 모두 수행하라는 지시가 아닙니다.\n';
for(const p of originals)out+='\n\n## '+p.title+' ['+p.id+']\n\n'+markdown(p.html)+'\n';
out+='\n\n## 자가 진단 분기와 해결 순서\n';
for(const d of scope.window.DIAGNOSTICS){out+='\n### '+d.label+' ['+d.id+']\n\n';if(d.q)out+=d.q+'\n';for(const [label,id]of d.choices||[])out+='- '+label+' → ['+id+']\n';for(const [i,step]of(d.steps||[]).entries())out+=(i+1)+'. '+step+'\n';if(d.link)out+='상세 안내: ['+d.link+']\n';}
out+='\n\n## 기능별 개발 프롬프트\n\n각 템플릿은 제안할 개선 요청입니다. 해당 개선이 이미 구현되어 있다는 의미가 아닙니다.\n';
for(const p of scope.window.AI_PROMPTS)out+='\n### '+p.title+'\n\n```text\n'+p.text+'\n```\n';
fs.writeFileSync('dist/AI_AGENT_GUIDE.md',out.split('\n').map(line=>line.trimEnd()).join('\n'));console.log('Generated AI guide: '+originals.length+' articles, '+scope.window.AI_PROMPTS.length+' implementation prompts.');
