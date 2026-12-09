#pragma once
#include <esp_http_server.h>
namespace Web {
using Console::MAX_CMD;
struct Request {uint32_t id=0;char text[MAX_CMD+1]{};};
static QueueHandle_t inbox=nullptr,outbox=nullptr;
static httpd_handle_t server=nullptr;
static bool consoleAP=false,isolatedAP=false;
static char apPass[17]{},token[17]{},webMessage[40]="ENTER START LOCAL WEB";
static uint32_t opened=0,sequence=0;
constexpr uint32_t SESSION_MS=600000;
void webDispatch(const char* raw,Console::Reply& out){
 char cmd[128]{};if(!NH::normalize(raw,cmd,sizeof cmd)||!NH::expand(cmd,sizeof cmd)){out.add("ERR invalid command\n");return;}
 const char* allowed[]={"PING","VERSION","BUILD","HEALTH","CHRONOS","FIELD STATUS","BLE STATUS","LORA STATUS","LORA PACKET","GPS STATUS","C5 INFO","SYSTEM","INFO","MEMORY","UPTIME","POWER","NETINFO","CAPS","BUS INFO","DISPLAY STATUS","WEB STATUS","NFC INFO","NFC STATUS","NFC NDEF","STATUS"};
 if(!strcmp(cmd,"HELP")){out.add("Read-only local console (shared aliases; C not allowed): PING VERSION BUILD HEALTH CHRONOS FIELD STATUS SYSTEM MEMORY UPTIME POWER NETINFO C5 INFO CAPS BUS INFO DISPLAY STATUS WEB STATUS NFC INFO NFC STATUS NFC NDEF BLE STATUS LORA STATUS LORA PACKET GPS STATUS STATUS\n");return;}
 if(!strcmp(cmd,"DICT")||!strncmp(cmd,"DICT ",5)||!strcmp(cmd,"ALIASES")){out.add("Read-only web: listed commands may require local access.\n");Console::dispatch(cmd,out,false);return;}
 for(auto a:allowed)if(!strcmp(cmd,a)){Console::dispatch(cmd,out,false);return;}out.add("ERR command not allowed over web\n");
}
static const char page[] PROGMEM=R"HTML(<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Night Heron</title><style>body{background:#0e0a14;color:#ebe5f5;font:15px monospace;max-width:850px;margin:24px auto;padding:0 16px}h1{color:#b770ff;font-size:22px;border-left:3px solid #ff9128;padding-left:10px}small{color:#ac9fbd}pre{font:14px/1.65 ui-monospace,SFMono-Regular,Consolas,monospace;color:#9bff5c;white-space:pre-wrap;overflow-wrap:anywhere;min-height:240px;max-height:55vh;overflow:auto;border:1px solid #352a46;padding:14px}input,button{font:inherit;color:#b770ff;background:#171221;border:1px solid #352a46;padding:9px}input{max-width:100%;box-sizing:border-box}form{display:flex;gap:8px}#cmd{flex:1;min-width:0}label{display:block;margin:12px 0}button{cursor:pointer;color:#ff9128} .quick{display:flex;gap:6px;flex-wrap:wrap;margin:8px 0}.quick button{padding:6px 9px}pre .out-line:nth-child(even){color:#ece7f3}pre .out-line.prompt{color:#f78de1}pre .out-line.error{color:#ffb35e}</style><h1>NIGHT HERON / CONSOLE</h1><small>LOCAL SESSION · FIELD INTELLIGENCE SYSTEM</small><label>Session code <input id="token" type="password" maxlength="16" autocomplete="off" spellcheck="false"></label><div class="quick"><button type="button" data-cmd="POWER">Power</button><button type="button" data-cmd="NETINFO">Network</button><button type="button" data-cmd="C5 INFO">C5</button><button type="button" data-cmd="LORA STATUS">Radio</button><button type="button" data-cmd="GPS STATUS">GNSS</button><button type="button" data-cmd="HEALTH">Health</button></div><pre id="out">NH&gt; HELP to list instruments.
</pre><form id="form"><input id="cmd" maxlength="127" autocomplete="off" spellcheck="false" placeholder="NH> HELP"><button id="send">OK</button></form><script>const o=document.getElementById('out'),c=document.getElementById('cmd'),t=document.getElementById('token'),b=document.getElementById('send');function append(s){const text=(o.textContent+s).slice(-16384);const frag=document.createDocumentFragment();const lines=text.split('\n');lines.forEach((line,i)=>{const span=document.createElement('span');span.className='out-line'+(line.startsWith('NH> ')?' prompt':line.startsWith('Connection lost;')?' error':'');span.textContent=line+(i<lines.length-1?'\n':'');frag.append(span)});o.replaceChildren(frag);o.scrollTop=o.scrollHeight}document.querySelectorAll('[data-cmd]').forEach(x=>x.onclick=()=>{if(!b.disabled){c.value=x.dataset.cmd;document.getElementById('form').requestSubmit()}});document.getElementById('form').onsubmit=async e=>{e.preventDefault();let x=c.value.trim();if(!x||b.disabled)return;b.disabled=true;c.value='';append('\nNH> '+x+'\n');try{let r=await fetch('/cmd',{method:'POST',headers:{'Content-Type':'text/plain','X-NH-Token':t.value},body:x,cache:'no-store'});append((await r.text())+'\n')}catch(e){append('Connection lost; check status before retry.\n')}finally{b.disabled=false;c.focus()}};</script></html>)HTML";
esp_err_t home(httpd_req_t* req){httpd_resp_set_type(req,"text/html; charset=utf-8");httpd_resp_set_hdr(req,"Cache-Control","no-store");httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");return httpd_resp_send(req,page,HTTPD_RESP_USE_STRLEN);}
esp_err_t fail(httpd_req_t* req,const char* status,const char* msg){httpd_resp_set_status(req,status);httpd_resp_set_hdr(req,"Cache-Control","no-store");httpd_resp_set_type(req,"text/plain");return httpd_resp_sendstr(req,msg);}
esp_err_t command(httpd_req_t* req){
 char supplied[17]{};if(httpd_req_get_hdr_value_str(req,"X-NH-Token",supplied,sizeof supplied)!=ESP_OK||strcmp(supplied,token))return fail(req,"403 Forbidden","Invalid session code");
 if(req->content_len==0||req->content_len>MAX_CMD)return fail(req,"413 Payload Too Large","Command must be 1-127 bytes");
 Request r{};r.id=++sequence;size_t got=0;uint32_t start=millis();while(got<req->content_len){if(millis()-start>=2000)return ESP_FAIL;int n=httpd_req_recv(req,r.text+got,req->content_len-got);if(n<=0)return ESP_FAIL;got+=n;}for(size_t i=0;i<got;i++)if((unsigned char)r.text[i]<32||(unsigned char)r.text[i]>126)return fail(req,"400 Bad Request","Printable ASCII only");
 static Console::Reply stale;while(xQueueReceive(outbox,&stale,0)==pdTRUE){}
 if(xQueueSend(inbox,&r,0)!=pdTRUE)return fail(req,"503 Service Unavailable","Command queue busy");
 uint32_t started=millis();while(millis()-started<1500){static Console::Reply response;if(xQueueReceive(outbox,&response,pdMS_TO_TICKS(50))==pdTRUE&&response.id==r.id){httpd_resp_set_type(req,"text/plain; charset=utf-8");httpd_resp_set_hdr(req,"Cache-Control","no-store");return httpd_resp_send(req,response.text,response.len);}}
 return fail(req,"503 Service Unavailable","Response timed out; command may have run. Check status.");
}
void webStop(){if(!consoleAP)return;if(server){if(httpd_stop(server)!=ESP_OK){snprintf(webMessage,sizeof webMessage,"STOP FAILED / RESTART");dirty=true;return;}server=nullptr;}if(inbox){vQueueDelete(inbox);inbox=nullptr;}if(outbox){vQueueDelete(outbox);outbox=nullptr;}if(isolatedAP){WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);}consoleAP=false;isolatedAP=false;Net::wipe(apPass,sizeof apPass);Net::wipe(token,sizeof token);snprintf(webMessage,sizeof webMessage,"OK START LOCAL WEB");dirty=true;}
void webStart(){
 if(consoleAP)return;if(Net::input||Nfc::state==Nfc::STARTING||Nfc::state==Nfc::SCANNING){snprintf(webMessage,sizeof webMessage,"WAIT FOR INSTRUMENT");dirty=true;return;}
 bool lan=Net::station&&Net::wasConnected&&WiFi.status()==WL_CONNECTED;
 if(!lan&&(Net::station||Net::enabled)){snprintf(webMessage,sizeof webMessage,"WAIT WIFI OR PAUSE IN NETWORK");dirty=true;return;}
 consoleAP=true;isolatedAP=!lan;
 snprintf(token,sizeof token,"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
 if(isolatedAP){WiFi.persistent(false);if(!WiFi.mode(WIFI_AP)||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK){webStop();snprintf(webMessage,sizeof webMessage,"WIFI INIT FAILED");return;}snprintf(apPass,sizeof apPass,"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());if(!WiFi.softAP("NightHeron",apPass,1,0,1)){webStop();snprintf(webMessage,sizeof webMessage,"AP FAILED");return;}}
 inbox=xQueueCreate(1,sizeof(Request));outbox=xQueueCreate(1,sizeof(Console::Reply));if(!inbox||!outbox){webStop();snprintf(webMessage,sizeof webMessage,"LOW MEMORY");return;}
 httpd_config_t config=HTTPD_DEFAULT_CONFIG();config.stack_size=8192;config.max_open_sockets=2;config.lru_purge_enable=true;config.recv_wait_timeout=2;config.send_wait_timeout=2;
 if(httpd_start(&server,&config)!=ESP_OK){webStop();snprintf(webMessage,sizeof webMessage,"HTTP INIT FAILED");return;}
 httpd_uri_t get{};get.uri="/";get.method=HTTP_GET;get.handler=home;httpd_uri_t post{};post.uri="/cmd";post.method=HTTP_POST;post.handler=command;
 if(httpd_register_uri_handler(server,&get)!=ESP_OK||httpd_register_uri_handler(server,&post)!=ESP_OK){webStop();snprintf(webMessage,sizeof webMessage,"HTTP ROUTE FAILED");return;}
 opened=millis();snprintf(webMessage,sizeof webMessage,isolatedAP?"WEB ACTIVE / ISOLATED AP":"WEB ACTIVE / LAN");dirty=true;
}
void tick(){if(!consoleAP)return;if(millis()-opened>=SESSION_MS||(!isolatedAP&&WiFi.status()!=WL_CONNECTED)){webStop();return;}Request req;if(inbox&&xQueueReceive(inbox,&req,0)==pdTRUE){static Console::Reply r;r.len=0;r.text[0]=0;r.id=req.id;webDispatch(req.text,r);xQueueOverwrite(outbox,&r);}}
}
