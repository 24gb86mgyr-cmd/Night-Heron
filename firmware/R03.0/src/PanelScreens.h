#pragma once
// Every PHOSPHOR instrument screen except the carousel, MeshCore and Zigbee/Thread. Included once by
// main.cpp after the state these screens show. Drawing only: nothing here starts, stops, arms or
// sends anything. Four rows per card; more facts means another card (UP/DOWN), never smaller text.
namespace Console {
enum Page:uint32_t{PG_CAROUSEL=1,PG_RADIO=0x100,PG_SYSTEM=0x200,PG_NET=0x300,PG_NFC=0x400,PG_BLE=0x500,PG_SETTINGS=0x600,PG_DICT=0x700,PG_WEXP=0x800,PG_MESH=0x900,PG_ZT=0xA00,PG_CHARGE=0xB00,PG_TEXT=0xC00};
static const char* healthReset();

// ---- RADIO ----
static void rxPage(uint32_t now,bool queued){
 char b[64],c[24];const auto& p=BenchRadio::profile;const char* status=BenchRadio::status;const bool on=BenchRadio::listening,error=BenchRadio::fault||!strncmp(status,"ERR",3);
 if(card()){
  if(on){
   if(BenchRadio::signalSamples)snprintf(b,sizeof b,"%.0f dBm",BenchRadio::liveRssi);else snprintf(b,sizeof b,"-- dBm");
   hero(b,SIGNAL);meter(0,BenchRadio::signalSamples?NHPanel::rssiPercent(int(BenchRadio::liveRssi),-125,-25):0,SIGNAL);
   snprintf(b,sizeof b,"%us",NH::remainingSeconds(now,BenchRadio::startAt,NH::RADIO_RX_MS));paint(1,L("LISTENING"),SIGNAL,b,AMBER);
  }else{
   hero(queued?HL("STARTING"):error?HL("RADIO ERROR"):BenchRadio::transmitting?HL("SENDING"):HL("RX OFF"),error?RED:AMBER);
   if(error)paragraph(0,status,2,RED);
   else{snprintf(b,sizeof b,"%.3f MHz",p.khz/1000.0);fact(0,"Frequency",b);text(1,strncmp(status,"IDLE",4)?status:L("ENTER STARTS LISTENING"),MUTED);}
  }
  char n[12];snprintf(b,sizeof b,"PACKETS %s",compact(BenchRadio::packets,n,sizeof n));snprintf(c,sizeof c,"ERRORS %s",compact(BenchRadio::rxErrors,n,sizeof n,999));
  paint(2,b,BenchRadio::packets?SIGNAL:IVORY,c,BenchRadio::rxErrors?AMBER:MUTED);
 }
 if(BenchRadio::packets){
  static char msg[256],lines[12][NH::Type::COLS+1];unsigned n=BenchRadio::lastBytes<255?BenchRadio::lastBytes:255;
  for(unsigned i=0;i<n;++i){const unsigned char u=BenchRadio::payload[i];msg[i]=u>=32&&u<=126?char(u):'.';}msg[n]=0;
  const unsigned used=NH::Type::wrap(msg,lines,12);
  for(unsigned at=0;at<used||!at;at+=3)if(card()){
   for(unsigned k=0;k<3&&at+k<used;++k)text(k,lines[at+k]);
   snprintf(b,sizeof b,"%.0f dBm",BenchRadio::rssi);snprintf(c,sizeof c,"SNR %.1f",BenchRadio::snr);paint(3,b,MUTED,c,MUTED);
  }
 }else if(card()){text(0,"NO MESSAGE YET",MUTED);text(1,"The last one received",MUTED);text(2,"is shown here.",MUTED);}
 if(card()){
  snprintf(b,sizeof b,"BW%u SF%u CR4/%u",p.bw,p.sf,p.cr);snprintf(c,sizeof c,"SYNC %02X",p.sync);paint(0,b,IVORY,c,IVORY);
  snprintf(b,sizeof b,"%d",BenchRadio::code);fact(1,"Radio code",b);snprintf(b,sizeof b,"%d",BenchRadio::lastRxError);fact(2,"Last RX error",b);
  fact(3,"LoRa cap",!BenchRadio::attempted?"NOT PROBED":BenchRadio::expander?"U214 IOE":"LEGACY?");
 }
 if(on||BenchRadio::active()||queued)footer("ENTER","STOP","H","KEYS");else footer("ENTER","LISTEN","H","KEYS");
}
static void gnssPage(uint32_t now,bool queued){
 char b[64];const auto& f=BenchGps::fix;const bool on=BenchGps::active,live=on&&f.fresh(now),have=f.valid||BenchGps::hasLastFix;const auto& pos=f.valid?f:BenchGps::lastFix;const uint16_t c=live?SIGNAL:AMBER;
 if(card()){
  hero(queued?HL("STARTING"):live?HL("LIVE FIX"):on?HL("SEARCHING"):have?HL("STALE FIX"):HL("GNSS OFF"),c);
  unsigned view=0,best=0;const bool seen=f.viewTotal(now,view)&&view>=f.satellites;
  if(seen)snprintf(b,sizeof b,"%u of %u",f.satellites,view);else snprintf(b,sizeof b,"%u",f.satellites);fact(0,"Satellites",b);
  char h[16]="HDOP --",cn[16]="";if(f.hasHdop)snprintf(h,sizeof h,"HDOP %.1f",f.hdop);if(f.viewBest(now,best))snprintf(cn,sizeof cn,"C/N0 %u",best);paint(1,h,MUTED,cn,MUTED);
  if(on){
   const bool late=now-BenchGps::started>=5000;
   if(late&&!BenchGps::bytes)text(2,"NO DATA FROM RECEIVER",RED);else if(late&&!BenchGps::valid)text(2,"NO VALID SENTENCES",RED);
   else{snprintf(b,sizeof b,"%us",NH::remainingSeconds(now,BenchGps::started,NH::GPS_ACQUIRE_MS));fact(2,"Time left",b);}
  }else text(2,queued?L("WAITING FOR THE RADIO"):strcmp(BenchGps::status,"IDLE")?BenchGps::status:L("ENTER STARTS IT"),MUTED);
 }
 if(card()){
  if(have){
   snprintf(b,sizeof b,"%+.6f\x7f",pos.lat);hero(b,c);snprintf(b,sizeof b,"%+.6f\x7f",pos.lon);hero2(b,c);
   if(live&&f.hasAlt){snprintf(b,sizeof b,"ALT %.1f m",f.alt);paint(2,b,IVORY,L("LIVE"),SIGNAL);}
   else{const unsigned long s=(now-pos.at)/1000;if(s<6000)snprintf(b,sizeof b,"%lus OLD",s);else snprintf(b,sizeof b,"%luh OLD",s/3600);paint(2,live?L("LIVE"):L("STALE"),c,b,c);}
  }else{hero("NO POSITION",AMBER);fact(0,"NMEA sentences",(unsigned long)BenchGps::valid);fact(1,"Rejected",(unsigned long)BenchGps::bad);text(2,"Needs a view of the sky",MUTED);}
 }
 if(card()){
  if(waypoint.valid&&live){
   const double rad=0.017453292519943295,a=f.lat*rad,z=waypoint.lat*rad,dl=(waypoint.lon-f.lon)*rad;double h=pow(sin((z-a)/2),2)+cos(a)*cos(z)*pow(sin(dl/2),2);h=h<0?0:h>1?1:h;
   const double distance=12742000.0*asin(sqrt(h)),bearing=fmod(atan2(sin(dl)*cos(z),cos(a)*sin(z)-sin(a)*cos(z)*cos(dl))/rad+360,360);
   if(distance<100000)snprintf(b,sizeof b,"%.0f m",distance);else snprintf(b,sizeof b,"%.0f km",distance/1000);hero(b,VIOLET);
   snprintf(b,sizeof b,"%.0f\x7f TRUE",bearing);fact(0,"Bearing home",b);
  }else{hero("HOME",VIOLET);text(0,waypoint.valid?L("SAVED / NEEDS LIVE FIX"):L("NOT SAVED YET"),MUTED);}
  text(1,waypointNotice,AMBER);
 }
 if(on||queued)footer("ENTER","STOP","S","SAVE HOME");else footer("ENTER","START","H","KEYS");
}
static void profilePage(){
 const auto& p=BenchRadio::profile;char v[6][16];static const char* const names[]={"Preset","Frequency","Bandwidth","Spreading","Coding","Sync"};
 snprintf(v[0],16,"%s",NH::presetName(p));snprintf(v[1],16,"%.3f MHz",p.khz/1000.0);snprintf(v[2],16,"%u kHz",p.bw);snprintf(v[3],16,"SF%u",p.sf);snprintf(v[4],16,"4/%u",p.cr);snprintf(v[5],16,"%02X / PRE %u",p.sync,p.preamble());
 const unsigned first=NH::Type::pageOf(radioProfileRow);for(unsigned i=first;i<6&&i<first+NH::Type::ROWS;++i)choice(i-first,names[i],v[i],i==radioProfileRow);
 const char* block=p.txBlock();if(first){text(2,block?L("TO TRANSMIT:"):L("CAN TRANSMIT"),block?MUTED:SIGNAL);if(block)text(3,block,AMBER);}
 pages(2,first/NH::Type::ROWS);footerState("ENTER","CHANGE",block?"NO TX":"TX OK",block?AMBER:SIGNAL);
}
// ARGUS owns the draft workflow (RadioDraft.h and its key handler); this only shows it. 56 characters
// need three rows here: breaks fall after characters 23 and 46.
static void textPage(uint32_t now,bool queued){
 using NH::Type::COLS;char b[32];const auto& g=BenchRadio::txGuard;const char* block=BenchRadio::profile.txBlock();
 const bool active=BenchRadio::active(),armed=g.available(now),cooling=g.sent&&uint32_t(now-g.last)<10000,busy=fieldBusy()&&!active&&!queued,ready=rawDraft.ready(),editing=rawDraft.editing;
 if(card()){
  if(!rawDraft.length&&!editing){text(0,"NO MESSAGE WRITTEN",MUTED);text(1,"T WRITES ONE",MUTED);}
  else if(editing){
   // Fixed breaks while typing, so the text never jumps; reviewed text breaks between words.
   for(unsigned i=0;i<3;++i){
    const size_t at=i*COLS;if(rawDraft.length<at){text(i,"");continue;}
    size_t n=rawDraft.length-at;if(n>COLS)n=COLS;memcpy(b,rawDraft.data+at,n);
    if(n<COLS&&rawDraft.length<NH::RadioDraft::limit&&rawDraft.length>=at)b[n++]='_';
    b[n]=0;text(i,b);
   }
  }else paragraph(0,rawDraft.data,3);
  if(editing){if(rawDraft.length==NH::RadioDraft::limit)bar(3,L("FULL"),L("DEL ERASES"));else text(3,"DEL ERASES",MUTED);entryBox(0,3);}
  else if(BenchRadio::fault)bar(3,L("RADIO FAULT"),L("REBOOT"),RED);
  else if(BenchRadio::transmitting)bar(3,L("SENDING"));
  else if(queued)bar(3,L("STARTING RADIO"));
  else if(busy)text(3,"ANOTHER SESSION IS ON",AMBER);
  else if(block)text(3,block,AMBER);
  else if(cooling){snprintf(b,sizeof b,"%us",NH::remainingSeconds(now,g.last,10000));paint(3,L("WAIT BETWEEN SENDS"),AMBER,b,AMBER);}
  else if(armed){snprintf(b,sizeof b,"%us",NH::remainingSeconds(now,g.armedAt,30000));bar(3,ready?L("ARMED"):L("ARMED FOR USB ONLY"),b,RED);}
  else if(!strncmp(BenchRadio::status,"ERR TX",6))text(3,BenchRadio::status,RED);
  else if(BenchRadio::txCount&&!strncmp(BenchRadio::status,"TX COMPLETE",11))paint(3,L("SENT / NO ACK"),SIGNAL,L("TX LOCKED"),MUTED);
  else text(3,"TX LOCKED",MUTED);
 }
 if(!editing&&card()){
  fact(0,"Sent",(unsigned long)BenchRadio::txCount);snprintf(b,sizeof b,"%d",BenchRadio::code);fact(1,"Radio code",b);fact(2,"Power","2 dBm");fact(3,"Antenna port","DUMMY LOAD",AMBER);
 }
 const bool some=rawDraft.length>0;
 if(editing)footerState("ENTER","REVIEW","TX OFF",MUTED);
 else if(queued||active)footer("ENTER","STOP","T","EDIT");
 else if(BenchRadio::fault||busy||cooling){if(some)footer("T","EDIT","H","KEYS");else footer("T","WRITE","H","KEYS");}
 else if(block){if(some)footer("T","EDIT","\1","PROFILE");else footer("T","WRITE","\1","PROFILE");}
 else if(armed){if(ready)footer("Y","SEND","T","EDIT");else footer("T","WRITE","H","KEYS");}
 else if(some)footer("ENTER","ARM","T","EDIT");else footer("T","WRITE","ENTER","ARM");
}
static void radioPanel(){
 static const char* const names[]={"RX","GNSS","PROFILE","TEXT"};const uint32_t now=millis();const bool queued=radioQueued();char b[20];
 screen(PG_RADIO+unsigned(radioPage)*2+(rawDraft.editing&&radioPage==NH::RadioPage::Test));
 if(radioPage==NH::RadioPage::Test&&rawDraft.editing)snprintf(b,sizeof b,"EDIT %u/%u",unsigned(rawDraft.length),unsigned(NH::RadioDraft::limit));else snprintf(b,sizeof b,"%s %u/4",names[unsigned(radioPage)],unsigned(radioPage)+1);
 header("RADIO",b);
 switch(radioPage){case NH::RadioPage::Position:gnssPage(now,queued);break;case NH::RadioPage::Profile:profilePage();break;case NH::RadioPage::Test:textPage(now,queued);break;default:rxPage(now,queued);break;}
 done();
}

// ---- SYSTEM ----
static void systemScreen(){
 static const char* const names[]={"POWER","DETAIL","HEALTH","BUS","ARCHIVE"};char b[64];snprintf(b,sizeof b,"%s %u/5",names[systemPage],unsigned(systemPage)+1);
 screen(PG_SYSTEM+systemPage);header("SYSTEM",b);auto& d=M5Cardputer.Display;
 const bool fresh=PowerStats::extraSeen&&uint32_t(millis()-PowerStats::extraAt)<=3000u;
 char vbus[16];if(fresh&&PowerStats::vbus>=0)snprintf(vbus,sizeof vbus,"%d mV",PowerStats::vbus);else snprintf(vbus,sizeof vbus,"N/A");
 if(systemPage==0){
  if(card()){
   const int pct=NHPanel::batteryPercent(PowerStats::batteryPercent,fresh);const uint16_t c=pct<0?MUTED:pct<=15?RED:pct<=30?AMBER:SIGNAL;
   if(pct>=0)snprintf(b,sizeof b,"%d%%",pct);else snprintf(b,sizeof b,"N/A");hero(b,c,6);
   d.drawRoundRect(112,25,112,22,3,c);d.fillRect(224,31,5,10,c);segmentMeter(116,29,106,14,10,pct,c);
   if(PowerStats::mv>0)snprintf(b,sizeof b,"%d mV",PowerStats::mv);else snprintf(b,sizeof b,"N/A");fact(0,"Battery (est.)",b);
   fact(1,"Charging","NOT MEASURED",MUTED);fact(2,"Mode",ecoMode?"ECO":"NORMAL",ecoMode?SIGNAL:IVORY);
  }
  if(card()){
   const uint64_t s=uint64_t(esp_timer_get_time()/1000000);snprintf(b,sizeof b,"%llud %02uh %02um",(unsigned long long)(s/86400),unsigned(s/3600%24),unsigned(s/60%60));fact(0,"Uptime",b);
   snprintf(b,sizeof b,"%u MHz",(unsigned)ESP.getCpuFreqMHz());fact(1,"CPU clock",b);
   if(fresh&&PowerStats::cpu[0]>=0&&PowerStats::cpu[1]>=0)snprintf(b,sizeof b,"%d%% / %d%%",PowerStats::cpu[0],PowerStats::cpu[1]);else snprintf(b,sizeof b,"N/A");fact(2,"CPU load",b);fact(3,"USB power",vbus);
  }
  footer("E","ECO","C","CHARGE ONLY");
 }else if(systemPage==1){
  if(card()){snprintf(b,sizeof b,"%d mV",PowerStats::lo);fact(0,"Lowest",b);snprintf(b,sizeof b,"%d mV",PowerStats::hi);fact(1,"Highest",b);snprintf(b,sizeof b,"%d mV",PowerStats::monitor.average);fact(2,"Average",b);snprintf(b,sizeof b,"%d mV",PowerStats::hi-PowerStats::lo);fact(3,"Span",b);}
  if(card()){
   snprintf(b,sizeof b,"%d mV",PowerStats::monitor.lastDelta);fact(0,"Last change",b);const bool ok=PowerStats::monitor.allow();fact(1,"Power guard",ok?"NORMAL":"CAUTION",ok?SIGNAL:AMBER);
   fact(2,"Guard events",(unsigned long)PowerStats::monitor.interventions);unsigned long brown=0;for(unsigned i=0;i<PowerStats::faults.count;++i){const auto& f=PowerStats::faults.at(i);if(f.code==1&&f.detail==ESP_RST_BROWNOUT)++brown;}fact(3,"Brownouts",brown,brown?RED:IVORY);
  }
  if(card()){
   snprintf(b,sizeof b,"%luK",(unsigned long)ESP.getFreeHeap()/1024);fact(0,"Heap free",b);snprintf(b,sizeof b,"%luK",(unsigned long)ESP.getMinFreeHeap()/1024);fact(1,"Heap lowest",b);
   snprintf(b,sizeof b,"%luK",(unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)/1024);fact(2,"Largest block",b);fact(3,"Faults logged",(unsigned long)PowerStats::faults.count);
  }
  if(card()){if(std::isfinite(PowerStats::temp))snprintf(b,sizeof b,"%.1f C",PowerStats::temp);else snprintf(b,sizeof b,"N/A");fact(0,"Chip temperature",b);fact(1,"USB power",vbus);text(3,"ENTER LISTS FAULTS",MUTED);}
  footer("R","RESET","H","KEYS");
 }else if(systemPage==2){
  constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;const unsigned total=heap_caps_get_total_size(caps),free=heap_caps_get_free_size(caps);unsigned pct=total?unsigned(uint64_t(free)*100/total):0;if(pct>100)pct=100;
  if(card()){snprintf(b,sizeof b,"%u KiB FREE",free/1024);hero(b,pct<15?RED:SIGNAL);meter(0,int(pct),pct<15?RED:SIGNAL);snprintf(b,sizeof b,"%u%%",pct);fact(1,"Heap free",b);snprintf(b,sizeof b,"%uK",(unsigned)heap_caps_get_largest_free_block(caps)/1024);fact(2,"Largest block",b);}
  if(card()){snprintf(b,sizeof b,"%uK",(unsigned)heap_caps_get_minimum_free_size(caps)/1024);fact(0,"Heap lowest",b);fact(1,"Last reset",healthReset(),esp_reset_reason()==ESP_RST_BROWNOUT?RED:IVORY);snprintf(b,sizeof b,"%u/64",evidence.count);fact(2,"Journal",b);fact(3,"Journal lost",(unsigned long)evidence.dropped);}
  footer("ENTER","REFRESH","H","KEYS");
 }else if(systemPage==3){
  if(card()){fact(0,"Grove I2C","100 kHz");fact(1,"G2 pin","SDA",AMBER);fact(2,"G1 pin","SCL",VIOLET);fact(3,"Other pins","5V / GND",MUTED);}
  if(card()){fact(0,"NFC reader","0x50");fact(1,"NFC session","ON REQUEST");fact(2,"H2 UART","NOT SET UP",MUTED);fact(3,"Bus scan","NEVER AUTO",MUTED);}
  footer("ENTER","REFRESH","H","KEYS");
 }else{
  using A=NH::ArchiveState;const auto s=archive.last;
  if(card()){
   hero(s==A::Ram?HL("NOT SAVED"):NH::archiveStateName(s),s==A::Verified?SIGNAL:s==A::Error?RED:AMBER);
   snprintf(b,sizeof b,"%u/%u",evidence.count,NH::EvidenceJournal::CAP);fact(0,"Rows in memory",b);fact(1,"Rows dropped",(unsigned long)evidence.dropped);
   if(s==A::Error||s==A::NoCard)text(2,archive.lastError,s==A::Error?RED:AMBER);else if(s==A::Verified)text(2,"\4 SHOWS THE FILE NAME",MUTED);else text(2,"ENTER SAVES TO SD",MUTED);
  }
  if(s==A::Verified&&card()){
   const char* slash=strrchr(archive.lastPath,'/');const char* name=slash?slash+1:archive.lastPath;snprintf(b,sizeof b,"%.*s",slash?int(slash-archive.lastPath):0,archive.lastPath);
   text(0,b,MUTED);paragraph(1,name,3,SIGNAL);
  }
  if(card()){
   snprintf(b,sizeof b,"%lu / %u ROWS",(unsigned long)evidence.generation,evidence.frozenCount);fact(0,"Snapshot",b);
   if(evidence.count){const auto& e=evidence.at(evidence.count-1);char c[16];snprintf(b,sizeof b,"HEAP %luK",(unsigned long)e.heap/1024);snprintf(c,sizeof c,"%u mV",unsigned(e.adc));paint(1,b,MUTED,c,MUTED);snprintf(b,sizeof b,"%04X",unsigned(e.flags));fact(2,"Flags",b);fact(3,"Faults",(unsigned long)e.faults);}
  }
  footer("ENTER","SAVE","H","KEYS");
 }
 done();
}

// ---- NETWORK ----
// A name that does not fit beside its label drops the label instead of losing characters.
static void named(unsigned i,const char* label,const char* value,uint16_t c=IVORY){if(strlen(label)+1+strlen(value)>NH::Type::COLS)paint(i,value,c);else paint(i,label,MUTED,value,c);}
static void networkScreen(){
 char b[80];
 if(Net::input){
  const bool secret=Net::input==2;screen(PG_NET+4+secret);snprintf(b,sizeof b,"%s %u",secret?"PASSWORD":"NAME",unsigned(Net::len));header("NETWORK",b);
  // The end of the entry with the cursor. A password only ever shows stars.
  char v[2*NH::Type::COLS+2]{};const size_t room=2*NH::Type::COLS-1,n=Net::len>room?room:Net::len;if(secret)memset(v,'*',n);else memcpy(v,Net::ssid+Net::len-n,n);v[n]='_';v[n+1]=0;
  snprintf(b,sizeof b,"%.*s",int(NH::Type::COLS),v);text(0,b);text(1,n+1>NH::Type::COLS?v+NH::Type::COLS:"");
  if(!strncmp(Net::status,"ENTER ",6))text(2,secret?L("8-63 CHARACTERS"):L("WI-FI NETWORK NAME"),MUTED);else paragraph(2,Net::status,2,AMBER);
  entryBox(0,2);
  if(secret)footer("ENTER","JOIN","ESC","CANCEL");else footer("ENTER","NEXT","ESC","CANCEL");
  done();return;
 }
 if(remoteSurvey){
  screen(PG_NET+6);header("NETWORK","C5 SCAN");
  if(remoteSurveyPending)text(0,"C5 IS SCANNING...",AMBER);
  else{constexpr size_t rows=NH::Type::ROWS;const size_t first=modeScroll.count>rows+modeScroll.offset?modeScroll.count-rows-modeScroll.offset:0;for(unsigned i=0;i<rows;++i)text(i,modeScroll.at(first+i),i%2?IVORY:SIGNAL);pages(unsigned((modeScroll.count+rows-1)/rows),unsigned((first+rows-1)/rows));}
  footer("ESC","BACK","H","KEYS");done();return;
 }
 if(Survey::visible){
  const bool detail=surveyDetails&&!Survey::running&&Survey::selected<Survey::count;
  screen(detail?PG_NET+0x40+Survey::selected:PG_NET+7);snprintf(b,sizeof b,"%u/%u",Survey::count?Survey::selected+1:0,Survey::count);header(detail?"NETWORK FOUND":"NETWORKS",Survey::running?"SCANNING":b);
  if(detail){
   const auto& a=Survey::rows[Survey::selected];char c[24],mac[18];
   if(card()){const unsigned n=paragraph(0,a.ssid[0]?a.ssid:"[hidden]",2,SIGNAL);snprintf(b,sizeof b,"%ld dBm",(long)a.rssi);snprintf(c,sizeof c,"CH %u",unsigned(a.channel));paint(n,b,IVORY,c,IVORY);paint(n+1,NH::authText(a.auth),IVORY,a.channel>14?L("5 GHz"):L("2.4 GHz"),IVORY);}
   if(card()){NH::bssidText(a.bssid,mac);text(0,"Access point",MUTED);text(1,mac);fact(2,"Heard by",a.remote?"C5 REMOTE":"S3 LOCAL");}
   if(Survey::canConnect())footer("C","CONNECT","\1","BACK");else footer("\1","BACK","H","KEYS");
  }else if(!Survey::count){hero(Survey::running?HL("SCANNING"):HL("NONE FOUND"),AMBER);paragraph(0,Survey::message,2,MUTED);footer("ENTER","SCAN","H","KEYS");}
  else{
   const unsigned first=NH::Type::pageOf(Survey::selected);
   for(unsigned j=first;j<Survey::count&&j<first+NH::Type::ROWS;++j){const auto& a=Survey::rows[j];char c[12];snprintf(b,sizeof b,"%s",a.ssid[0]?a.ssid:"[hidden]");snprintf(c,sizeof c,"%ld %s",(long)a.rssi,a.channel>14?"5G":"2G");if(j==Survey::selected)bar(j-first,b,c);else paint(j-first,b,SIGNAL,c,IVORY);}
   pages((Survey::count+NH::Type::ROWS-1)/NH::Type::ROWS,first/NH::Type::ROWS);footer("ENTER","SCAN","\2","DETAILS");
  }
  done();return;
 }
 const bool linked=Net::station&&Net::wasConnected&&WiFi.status()==WL_CONNECTED,c5=!strcmp(C5::health(),"ONLINE");const char* ssid=Net::savedOK?Net::saved.ssid:"NONE SAVED";
 screen(PG_NET);header("NETWORK","WI-FI 1/2");
 if(card()){
  hero(linked?HL("ONLINE"):Net::joining?HL("JOINING"):Net::enabled?HL("RETRYING"):Net::savedOK?HL("WI-FI OFF"):HL("NOT SET UP"),linked?SIGNAL:AMBER);
  named(0,"Name",ssid);fact(1,"Address",linked?WiFi.localIP().toString().c_str():"NONE");
  if(c5)snprintf(b,sizeof b,"ONLINE %lu ms",(unsigned long)C5::heartbeatMs);else snprintf(b,sizeof b,"%s",C5::health());named(2,"C5",b,c5?SIGNAL:AMBER);
 }
 if(card()){
  const unsigned n=paragraph(0,Net::status,2,linked?SIGNAL:AMBER);named(n,"Profile",Net::profileState());fact(n+1,"Wi-Fi at boot",settings.autoConnect?"ON":"OFF");
 }
 if(strlen(ssid)>NH::Type::COLS&&card()){text(0,"Full network name",MUTED);paragraph(1,ssid,2);}
 footer("ENTER","SCAN","H","KEYS");done();
}
static void webScreen(){
 char b[64];screen(PG_NET+8+Web::active());header("NETWORK","WEB 2/2");
 if(Web::active()){
  const auto ip=(Web::isolatedAP?WiFi.softAPIP():WiFi.localIP()).toString();const unsigned secs=NHPanel::secondsLeft(millis(),Web::opened,Web::SESSION_MS);
  if(card()){text(0,"OPEN IN A BROWSER",MUTED);snprintf(b,sizeof b,"http://%s",ip.c_str());text(1,b,VIOLET);text(2,"SESSION CODE",MUTED);text(3,Web::token,AMBER);}
  if(card()){if(Web::isolatedAP){text(0,"JOIN WI-FI",MUTED);text(1,"NightHeron",SIGNAL);text(2,"PASSWORD",MUTED);text(3,Web::apPass,AMBER);}else{text(0,"ON YOUR OWN NETWORK",SIGNAL);text(1,"C5 link stays up",MUTED);}}
  if(card()){text(0,"READ ONLY",MUTED);snprintf(b,sizeof b,"%02u:%02u",secs/60,secs%60);fact(1,"Time left",b,secs<60?AMBER:IVORY);text(2,"Keep the code private",MUTED);}
  footer("ENTER","STOP","H","KEYS");
 }else{hero("WEB OFF",AMBER);paragraph(0,strcmp(Web::webMessage,"ENTER START LOCAL WEB")&&strcmp(Web::webMessage,"OK START LOCAL WEB")?Web::webMessage:L("ENTER STARTS IT"),2,IVORY);text(2,"For LAN, join Wi-Fi",MUTED);footer("ENTER","START","\1","WI-FI");}
 done();
}
}
namespace Console {
// ---- NFC ----
static void nfcPanel(){
 char b[32];const bool result=Nfc::state==Nfc::RESULT,busy=Nfc::busy(),failed=Nfc::state==Nfc::ERROR,armed=nfcGuard.available(millis()),locked=nfcGuard.restricted&&!armed;
 screen(PG_NFC+result);header("NFC",armed?"ARMED":result?"RESULT":"READER",armed?RED:AMBER);
 if(result){
  if(card()){const unsigned n=paragraph(0,Nfc::message,2,strstr(Nfc::message,"REFUSED")||strstr(Nfc::message,"FAILED")||strstr(Nfc::message,"MISMATCH")?RED:SIGNAL);if(Nfc::uid[0])paragraph(n,Nfc::uid,NH::Type::ROWS-n,IVORY);if(Nfc::rfWarning)bar(3,L("RF SHUTDOWN WARNING"),"",RED);}
  if(card()){const unsigned n=paragraph(0,Nfc::type[0]?Nfc::type:L("TYPE UNKNOWN"),2);if(Nfc::ndefStatus[0])paragraph(n,Nfc::ndefStatus,2,VIOLET);}
  if(card()){snprintf(b,sizeof b,"%u BYTES",Nfc::userBytes);fact(0,"User memory",b);snprintf(b,sizeof b,"%u BYTES",Nfc::totalBytes);fact(1,"Total memory",b);snprintf(b,sizeof b,"%04X",Nfc::atqa);fact(2,"ATQA",b);snprintf(b,sizeof b,"%02X",Nfc::sak);fact(3,"SAK",b);}
 }else{
  hero(failed?HL("NFC ERROR"):busy?(Nfc::state==Nfc::EMULATING?HL("EMULATING"):Nfc::state==Nfc::SCANNING?HL("HOLD A TAG"):HL("STARTING")):pendingField==FieldOp::NfcRead||pendingField==FieldOp::NfcWrite?HL("STARTING"):armed?HL("ARMED"):locked?HL("LOCKED"):HL("READY"),failed?RED:busy||armed?AMBER:MUTED);
  if(failed||busy)paragraph(0,Nfc::message,2,failed?RED:IVORY);
  else if(armed){text(0,"ENTER READS A TAG");text(1,"W WRITES A TEST TAG");}
  else if(locked){text(0,"ENTER ARMS ONE SESSION");text(1,"Runs nothing by itself",MUTED);}
  else text(0,"ENTER READS A TAG");
  if(Nfc::rfWarning)bar(2,L("RF SHUTDOWN WARNING"),"",RED);else{if(Nfc::attempts)snprintf(b,sizeof b,"CODE %d x%u",Nfc::lastAck,Nfc::attempts);else snprintf(b,sizeof b,"NOT TRIED");fact(2,"Reader reply",b);}
 }
 if(busy)footer("X","CANCEL","H","KEYS");else if(armed)footer("ENTER","READ","W","WRITE");else if(locked)footer("ENTER","ARM","H","KEYS");else footer("ENTER","READ","H","KEYS");
 done();
}

// ---- BLE ----
static void blePanel(){
 char b[32],c[16];constexpr unsigned rows=NH::Type::ROWS;BenchBle::Entry entries[rows];unsigned count,reports;bool full;
 portENTER_CRITICAL(&BenchBle::mux);count=BenchBle::count;reports=BenchBle::reports;full=BenchBle::full;if(bleOffset>=count)bleOffset=0;const unsigned left=count-bleOffset,n=left<rows?left:rows;memcpy(entries,BenchBle::entries+bleOffset,n*sizeof(entries[0]));portEXIT_CRITICAL(&BenchBle::mux);
 const bool queued=pendingField==FieldOp::Ble;
 screen(PG_BLE);if(BenchBle::running||queued)snprintf(b,sizeof b,queued?"STARTING":"SCANNING");else snprintf(b,sizeof b,count?"%u%s SEEN / dBm":"%u%s SEEN",count,full?"+":"");header("BLE",b);
 if(!count){
  hero(BenchBle::fault?HL("BLE FAULT"):BenchBle::running?HL("SCANNING"):queued?HL("STARTING"):HL("BLE IDLE"),BenchBle::fault?RED:BenchBle::running||queued?AMBER:MUTED);
  if(BenchBle::fault)paragraph(0,BenchBle::status,2,RED);else{text(0,BenchBle::running?BenchBle::status:L("ENTER SCANS FOR 5 s"));text(1,"Listens only",MUTED);}
 }else{
  for(unsigned i=0;i<n;++i){snprintf(b,sizeof b,"%s",entries[i].name[0]?entries[i].name:"(unnamed)");snprintf(c,sizeof c,"%d",entries[i].rssi);paint(i,b,SIGNAL,c,entries[i].rssi<-85?MUTED:IVORY);}
  pages((count+rows-1)/rows,bleOffset/rows);
 }
 (void)reports;if(BenchBle::running)footer("X","STOP","H","KEYS");else footer("ENTER","SCAN","H","KEYS");
 done();
}

// ---- SETTINGS ----
static void settingsScreen(){
 static const char* const names[]={"Brightness","Boot splash","Idle timeout","Fault telemetry","Wi-Fi at boot","High contrast"};
 const auto& s=settingsDraft;char v[NH::UserSettings::ROWS][8];
 snprintf(v[0],8,"%u/10",s.brightness);snprintf(v[1],8,"%u s",s.bootSeconds);snprintf(v[2],8,"%u s",s.idleSeconds);snprintf(v[3],8,"%s",s.logMode?"UDP":"OFF");snprintf(v[4],8,"%s",s.autoConnect?"ON":"OFF");snprintf(v[5],8,"%s",s.highContrast?"ON":"OFF");
 const bool changed=memcmp(&settingsDraft,&settings,sizeof settings)!=0;
 screen(PG_SETTINGS,NH::powerBrightness(s.active(),ecoMode));header("SETTINGS",changed?"NOT SAVED":"SAVED",changed?AMBER:SIGNAL);
 const unsigned first=NH::Type::pageOf(settingsRow);
 for(unsigned i=first;i<NH::UserSettings::ROWS&&i<first+NH::Type::ROWS;++i){char value[16];snprintf(value,sizeof value,i==settingsRow?"\1 %s \2":"%s",v[i]);choice(i-first,names[i],value,i==settingsRow);}
 pages((NH::UserSettings::ROWS+NH::Type::ROWS-1)/NH::Type::ROWS,first/NH::Type::ROWS);
 if(changed)footer("ENTER","SAVE","ESC","DISCARD");else footer("\1\2","CHANGE","H","KEYS");
 done();
}

// ---- DICTIONARY (Fn+D in the Terminal) ----
static void dictionaryScreen(){
 constexpr unsigned rows=NH::Type::ROWS;constexpr unsigned known=sizeof(NH::dictionary)/sizeof(NH::dictionary[0]);char b[48];
 const unsigned total=dictionaryCount();if(dictionarySelected>=total)dictionarySelected=total?total-1:0;dictionaryOffset=NH::Type::pageOf(dictionarySelected);
 auto entry=[&](unsigned i,const char*& name,const char*& alias){name=alias="";if(i<known){name=NH::dictionary[i].name;alias=NH::dictionary[i].alias;}else if(auto e=customAt(i)){name=e->target;alias=e->name;}return strlen(name)+1+strlen(alias)<=NH::Type::COLS;};
 const char *name,*alias;screen(PG_DICT);
 // An entry too wide for its row keeps its name; the title then shows its alias.
 const bool fits=entry(dictionarySelected,name,alias);char title[20];snprintf(title,sizeof title,fits?"DICTIONARY":"ALIAS %.8s",alias);snprintf(b,sizeof b,"%u/%u",total?dictionarySelected+1:0,total);header(title,b);
 for(unsigned i=0;i<rows&&dictionaryOffset+i<total;++i){const unsigned n=dictionaryOffset+i;const bool ok=entry(n,name,alias);if(n==dictionarySelected)bar(i,name,ok?alias:"");else paint(i,name,n<known?SIGNAL:VIOLET,ok?alias:"",IVORY);}
 pages((total+rows-1)/rows,dictionaryOffset/rows);
 if(dictionarySelected>=known)footer("E","EDIT","DEL","REMOVE");else footer("ENTER","EXPLAIN","H","KEYS");
 done();
}

// ---- C5 BRIDGE STATUS (Fn+C in WEXP) ----
static void wexpStatusScreen(){
 char b[64];const uint32_t now=millis();const char* health=C5::health();const bool online=!strcmp(health,"ONLINE"),fresh=C5::peer.fresh(now);
 screen(PG_WEXP);header("C5 BRIDGE","STATUS");
 if(card()){
  hero(!strcmp(health,"LOCAL LINK REQUIRED")?HL("NO WI-FI LINK"):health,online?SIGNAL:AMBER);
  if(online)snprintf(b,sizeof b,"%lu ms",(unsigned long)C5::heartbeatMs);else snprintf(b,sizeof b,"NOT CURRENT");fact(0,"Round trip",b);
  fact(1,"Missed replies",(unsigned long)C5::beatFailures,C5::beatFailures?AMBER:IVORY);
  if(online)snprintf(b,sizeof b,"%lus AGO",(unsigned long)(now-C5::heartbeatAt)/1000);else snprintf(b,sizeof b,"NONE");fact(2,"Last reply",b);
 }
 if(card()){fact(0,"C5 identity",fresh?"FRESH":C5::peer.seen?"STALE":"NOT SEEN",fresh?SIGNAL:AMBER);if(C5::peer.seen)paragraph(1,C5::peer.version,3,VIOLET);}
 if(card()){text(0,"BLE BEACON",MUTED);BenchBle::peerText(b,sizeof b,now);paragraph(1,b,2);}
 footer("ESC","TERMINAL","\3\4","MORE");done();
}

// ---- CHARGE ONLY ----
// Any key only wakes the screen here, so the two cards take turns with the 10 s battery sample.
static void chargeScreen(uint32_t sample,uint8_t brightness){
 const bool quiet=chargeGate.state==NH::ChargeGate::State::Quiet;char b[32];
 if(frame.page==PG_CHARGE)cardSel=uint8_t(sample/10000%2);
 screen(PG_CHARGE,brightness);header("CHARGE ONLY",quiet?"QUIET":"FAULT",quiet?SIGNAL:RED);
 if(card()){snprintf(b,sizeof b,"%d mV",chargeMv);hero(b,VIOLET);text(0,chargeReason,quiet?SIGNAL:AMBER);text(1,"CHARGES IF SWITCH IS ON");text(2,"Charging not measurable",MUTED);}
 if(card()){snprintf(b,sizeof b,"%u MHz",(unsigned)ESP.getCpuFreqMHz());fact(0,"CPU clock",b);fact(1,"Scheduler","SUSPENDED");fact(2,"Cap sleep","NOT VERIFIED",AMBER);text(3,"Any key lights screen",MUTED);}
 footer("HOLD ENTER 2s","RESUME");done();
}

// ---- H: the keys of whatever is on screen ----
static constexpr KeyHelp helpCarousel[]={{"\1\2","CHOOSE A CARD"},{"ENTER","OPEN IT"},{"1 to 8","OPEN A MODULE"},{"9","ZIGBEE/THREAD"},{"0","MESHCORE"},{"G","GNSS"},{"M","FIND MESHCORE"},{"Fn+T","TERMINAL"}};
static constexpr KeyHelp helpRx[]={{"ENTER","START OR STOP"},{"\1\2","OTHER PAGES"},{"\3\4","MESSAGE, DETAIL"},{"ESC","STOP, GO HOME"},{"S","STATUS TEXT"},{"V","VERSION TEXT"},{"Fn+T","TERMINAL"}};
static constexpr KeyHelp helpGnss[]={{"ENTER","START OR STOP"},{"\3\4","POSITION, HOME"},{"S","SAVE AS HOME"},{"\1\2","OTHER PAGES"},{"ESC","STOP, GO HOME"},{"Fn+T","TERMINAL"}};
static constexpr KeyHelp helpProfile[]={{"\3\4","CHOOSE A FIELD"},{"ENTER","NEXT VALUE"},{"\1\2","OTHER PAGES"},{"ESC","GO HOME"},{"Fn+T","TERMINAL"}};
static constexpr KeyHelp helpText[]={{"T","WRITE OR EDIT"},{"ENTER","ARM FOR 30 s"},{"Y","SEND IF ARMED"},{"\1\2","OTHER PAGES"},{"\3\4","TX DETAIL"},{"ESC","HOME, KEEP TEXT"},{"USB","CLI IF NO TEXT"}};
static constexpr KeyHelp helpWifi[]={{"ENTER","SCAN NETWORKS"},{"C","CONNECT SAVED"},{"N","NEW NETWORK"},{"\3\4","MORE DETAIL"},{"\1\2","WEB CONSOLE"},{"R","RESUME WI-FI"},{"X","WI-FI OFF"},{"F","FORGET SAVED"},{"2","C5 SCAN 2.4 GHz"},{"5","C5 SCAN 5 GHz"},{"ESC","GO HOME"}};
static constexpr KeyHelp helpSurvey[]={{"\3\4","CHOOSE"},{"\2","DETAILS"},{"\1","BACK TO LIST"},{"C","JOIN (DETAILS)"},{"ENTER","SCAN AGAIN"},{"S","CLOSE LIST"},{"ESC","CLOSE LIST"}};
static constexpr KeyHelp helpWeb[]={{"ENTER","START OR STOP"},{"\3\4","ACCESS, TIME"},{"\1\2","WI-FI PAGE"},{"ESC","STOP, WI-FI"}};
static constexpr KeyHelp helpSystem[]={{"\1\2","OTHER PAGES"},{"\3\4","MORE DETAIL"},{"ENTER","PAGE ACTION"},{"E","ECO MODE"},{"N","NORMAL MODE"},{"C","CHARGE ONLY"},{"R","RESET MIN/MAX"},{"ESC","GO HOME"}};
static constexpr KeyHelp helpNfc[]={{"ENTER","ARM, THEN READ"},{"W","WRITE TEST TAG"},{"X","CANCEL"},{"\3\4","TAG DETAIL"},{"ESC","GO HOME"}};
static constexpr KeyHelp helpBle[]={{"ENTER","SCAN 5 s"},{"X","STOP"},{"\3\4","OTHER DEVICES"},{"ESC","GO HOME"}};
static constexpr KeyHelp helpSettings[]={{"\3\4","CHOOSE"},{"\1\2","CHANGE VALUE"},{"ENTER","SAVE"},{"R","DEFAULT VALUES"},{"W","SET UP WI-FI"},{"ESC","HOME, NO SAVE"}};
static constexpr KeyHelp helpDictionary[]={{"\3\4","CHOOSE"},{"\1\2","PREV/NEXT PAGE"},{"ENTER","EXPLAIN OR EDIT"},{"N","NEW ALIAS"},{"E","EDIT AN ALIAS"},{"DEL","REMOVE ALIAS"},{"ESC","TERMINAL"}};
static constexpr KeyHelp helpMesh[]={{"G","PAGER RX ONLY"},{"I","FIRST UNREAD"},{"ENTER","START/STOP RX"},{"L","SWITCH PROFILE"},{"\1\2","CONTACTS, INBOX"},{"\3\4","CHOOSE OR READ"},{"P","PUBLIC MESSAGE"},{"D","DIRECT MESSAGE"},{"A","ARM TX (LAB)"},{"V","SEND ADVERT"},{"USB","MESH TIME <utc>"},{"ESC","STOP, GO BACK"}};
static constexpr KeyHelp helpZigbee[]={{"\1\2","THREAD TAB"},{"\3\4","JOB, FIRMWARE"},{"R","REFRESH"},{"S","SCAN"},{"E","ENERGY SCAN"},{"D","DEVICES"},{"N","NEIGHBORS"},{"A","REPORTS"},{"J","JOB RESULTS"},{"X","CANCEL JOB"},{"F","FORM NETWORK"},{"P","OPEN JOINING"},{"C","CLOSE JOINING"},{"L","LEAVE NETWORK"},{"ESC","GO BACK"}};
static constexpr KeyHelp helpThread[]={{"\1\2","ZIGBEE TAB"},{"\3\4","JOB, FIRMWARE"},{"R","REFRESH"},{"S","SCAN"},{"E","ENERGY SCAN"},{"D","NEIGHBORS"},{"N","ROUTERS"},{"A","ADDRESSES"},{"J","JOB RESULTS"},{"X","CANCEL JOB"},{"F","FORM NETWORK"},{"K","JOIN NETWORK"},{"L","LEAVE NETWORK"},{"ESC","GO BACK"}};
static constexpr KeyHelp helpList[]={{"\3\4","CHOOSE"},{"\1\2","OTHER PAGES"},{"ENTER","OPEN DEVICE"},{"R","REFRESH"},{"ESC","GO BACK"}};
static constexpr KeyHelp helpDevice[]={{"\3\4","ENDPOINT"},{"I","INTERVIEW"},{"B","READ BASIC"},{"S","READ STATE"},{"O","TURN ON"},{"F","TURN OFF"},{"T","TOGGLE"},{"R","REFRESH"},{"ESC","GO BACK"}};
static_assert(helpFits(helpCarousel)&&helpFits(helpRx)&&helpFits(helpGnss)&&helpFits(helpProfile)&&helpFits(helpText)&&helpFits(helpWifi)&&helpFits(helpSurvey)&&helpFits(helpWeb)&&helpFits(helpSystem)&&helpFits(helpNfc)&&helpFits(helpBle)&&helpFits(helpSettings)&&helpFits(helpDictionary)&&helpFits(helpMesh)&&helpFits(helpZigbee)&&helpFits(helpThread)&&helpFits(helpList)&&helpFits(helpDevice),"a key name over 7 or an action over 15 characters does not fit its column");
}
