#pragma once
// Read-only diagnostic AP protocol. No profile/settings routes, no command
// authority, no external assets, and no interpretation of user input as data.
#include <string_view>
#include <cstddef>
namespace gaggia::bench::net {
constexpr size_t requestCap=4096;
enum class Route {Pending,Reject,Missing,Page,Script,Status};
inline char lower(char c){return c>='A'&&c<='Z'?char(c+('a'-'A')):c;}
inline bool same(std::string_view a,std::string_view b){if(a.size()!=b.size())return false;for(size_t i=0;i<a.size();++i)if(lower(a[i])!=lower(b[i]))return false;return true;}
inline std::string_view trim(std::string_view s){while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);while(!s.empty()&&(s.back()==' '||s.back()=='\t'))s.remove_suffix(1);return s;}
inline Route parse(std::string_view s,bool tls=true){
    if(s.size()>requestCap)return Route::Reject;
    for(unsigned char c:s)if(c==0||c==127||(c<32&&c!='\r'&&c!='\n'&&c!='\t'))return Route::Reject;
    const auto end=s.find("\r\n\r\n");if(end==s.npos)return s.size()==requestCap?Route::Reject:Route::Pending;
    if(end+4!=s.size())return Route::Reject;
    const auto first=s.find("\r\n");const auto line=s.substr(0,first);
    if(line.substr(0,4)!="GET "||line.size()<14||line.substr(line.size()-9)!=" HTTP/1.1")return Route::Reject;
    const auto path=line.substr(4,line.size()-13);if(path.empty()||path.front()!='/'||path.find(' ')!=path.npos)return Route::Reject;
    bool host=false,origin=false,length=false,site=false;size_t pos=first+2;unsigned headers=0;
    while(pos<end){const auto next=s.find("\r\n",pos);if(next==s.npos||next>end||++headers>48)return Route::Reject;auto h=s.substr(pos,next-pos);pos=next+2;const auto colon=h.find(':');if(colon==h.npos||colon==0)return Route::Reject;
        auto name=h.substr(0,colon);auto value=trim(h.substr(colon+1));for(char c:name)if(!((lower(c)>='a'&&lower(c)<='z')||(c>='0'&&c<='9')||c=='-'))return Route::Reject;
        if(value.find('\r')!=value.npos||value.find('\n')!=value.npos)return Route::Reject;
        if(same(name,"host")){if(host||(value!="192.168.4.1"&&value!=(tls?"192.168.4.1:443":"192.168.4.1:80")))return Route::Reject;host=true;}
        else if(same(name,"content-length")){if(length||value!="0")return Route::Reject;length=true;}
        else if(same(name,"transfer-encoding")||same(name,"upgrade")||same(name,"expect"))return Route::Reject;
        else if(same(name,"origin")){if(origin||value!=(tls?"https://192.168.4.1":"http://192.168.4.1"))return Route::Reject;origin=true;}
        else if(same(name,"sec-fetch-site")){if(site||(value!="same-origin"&&value!="none"))return Route::Reject;site=true;}
    }
    if(!host)return Route::Reject;
    if(path=="/")return Route::Page;
    if(path=="/bench.js")return Route::Script;
    if(path=="/api/v1/bench")return Route::Status;
    return Route::Missing;
}
inline constexpr char page[]=R"HTML(<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><link rel="icon" href="data:,"><title>Gaggia WP58 USB runtime bench</title><style>body{font:16px system-ui;max-width:820px;margin:32px auto;padding:0 16px;background:#f3f6f5;color:#17312d}h1{font-size:28px}aside{background:#fff3cf;padding:16px}pre{white-space:pre-wrap;background:white;padding:20px;border:1px solid #cbd8d4}dt{font-weight:bold}dd{margin:0 0 12px}button{padding:8px 14px}</style><h1>Gaggia WP58 network bench</h1><aside>USB only. Simulated machine, no actuator control. All pressure, temperature, flow and weight values are synthetic or estimated. No machine settings or credentials are accepted.</aside><p id="status">Connecting...</p><button id="pause">Pause traffic</button><dl><dt>Test epoch / event rate</dt><dd id="epoch">--</dd><dt>Controller timing</dt><dd id="timing">--</dd><dt>Network / heap</dt><dd id="network">--</dd><dt>Simulated telemetry (loaded epochs only)</dt><dd><pre id="data">--</pre></dd></dl><script src="/bench.js" defer></script></html>)HTML";
inline constexpr char script[]=R"JS('use strict';(()=>{const $=id=>document.getElementById(id);let paused=false,running=false;const show=(id,x)=>$(id).textContent=x;const btn=$('pause');btn.onclick=()=>{paused=!paused;btn.textContent=paused?'Resume traffic':'Pause traffic';};async function poll(){if(running)return;running=true;try{if(paused||document.hidden){show('status',paused?'Paused':'Hidden tab: paused');return;}const ctrl=new AbortController();const timeout=setTimeout(()=>ctrl.abort(),5000);try{const r=await fetch('/api/v1/bench',{cache:'no-store',signal:ctrl.signal});if(!r.ok)throw Error('HTTP '+r.status);const d=await r.json();if(d.revision!==58||d.synthetic_only!==true)throw Error('Unexpected schema');show('status',location.protocol==='https:'?'HTTPS live - read only':'HTTP live - isolated synthetic bench only');show('epoch',`${d.epoch} / ${d.rate} Hz / ${d.loaded?'loaded':'baseline with Wi-Fi enabled'}`);show('timing',`steps ${d.steps}; max execution ${d.max_exec_us} us; missed ${d.deadline_miss}; skipped ${d.skipped}`);show('network',`TLS handshakes ${d.handshakes}; HTTP API ${d.http_api}; HTTPS API ${d.https_api}; free heap ${d.heap} B`);show('data',d.telemetry&&d.telemetry.fresh?JSON.stringify(d.telemetry,null,2):'No fresh simulated telemetry');}finally{clearTimeout(timeout);}}catch(e){show('status','Unavailable: '+e.message);show('data','No fresh simulated telemetry');}finally{running=false;setTimeout(poll,500);}}poll();})();)JS";
}
