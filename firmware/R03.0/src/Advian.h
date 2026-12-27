#pragma once
// Included inside Console after the local deck entry points.
namespace ADVian {
namespace Lk=AdvianLink;
enum View { Home, Host, User, Session };
static View view=Home;
static bool active=false;
static char edit[96]{},rows[5][24]{};
static unsigned len=0,x=0,esc=0;
// Set only by the C5 menu: offers one fixed, read-only command. Nothing is sent until ENTER is pressed,
// because output from the Pi (a banner, a slow start) does not prove its shell is ready.
static bool wantHistory=false;
static Lk::Stage last=Lk::Off;
static void clearEdit(){Lk::wipe(edit,sizeof edit);len=0;}
static void resetRows(){memset(rows,' ',sizeof rows);for(auto& r:rows)r[23]=0;x=esc=0;}
static void leave(){
 wantHistory=false;Lk::cancel=true;clearEdit();resetRows();active=false;view=Home;
 if(Lk::stage==Lk::Failed)Lk::stage=Lk::Off;
 invalidate();dirty=true;
}
static void nextRow(){memmove(rows,rows+1,sizeof rows[0]*4);memset(rows[4],' ',23);x=0;}
static void feed(unsigned char c){
 if(esc==1){esc=c=='['?2:c==']'?3:0;return;}
 if(esc==2){if(c>=64&&c<=126){if(c=='K'&&x<23)memset(rows[4]+x,' ',23-x);esc=0;}return;}
 if(esc==3){if(c==7)esc=0;else if(c==27)esc=1;return;}
 if(c==27){esc=1;return;}
 if(c=='\r'){x=0;return;}
 if(c=='\n'){nextRow();return;}
 if(c==8){if(x)--x;return;}
 if(c==9){unsigned n=8-x%8;while(n--)feed(' ');return;}
 if(c<32||c==127)return;
 if(x>=23)nextRow();
 rows[4][x++]=c<127?char(c):'?';
}
static void tick(){
 if(!active)return;
 if(nav.state(millis())!=NH::Screen::Status){leave();return;}
 if(view!=Session)return;
 auto state=Lk::stage.load();
 if(last!=state){last=state;dirty=true;invalidate();}
 if(state==Lk::Off){leave();return;}
 char b[256];int n=Lk::receive(b,sizeof b);
 if(n)dirty=true;
 for(int i=0;i<n;++i)feed((unsigned char)b[i]);
}
static void home(){
 if(Lk::stage==Lk::Failed)Lk::stage=Lk::Off;
 if(Lk::stage!=Lk::Off){toast("SSH CLOSING");return;}
 active=true;view=Home;wantHistory=false;clearEdit();resetRows();invalidate();
}
// Reuse the authenticated SSH shell as the P4 keyboard and mirror.
static void remote(){
 if(!Net::station||WiFi.status()!=WL_CONNECTED){toast("CONNECT WI-FI FIRST");return;}
 if(fieldBusy()||Survey::running||Web::active()){toast("STOP ACTIVE JOB");return;}
 home();if(active){view=Host;wantHistory=false;}
}
static void history(){
 if(!Net::station||WiFi.status()!=WL_CONNECTED){toast("NO WI-FI LINK");return;}
 if(fieldBusy()||Survey::running||Web::active()){toast("STOP ACTIVE JOB");return;}
 home();if(active){view=Host;wantHistory=true;}
}
static void key(const Keys& k,bool enter,bool escape){
 const auto state=Lk::stage.load();
 if(escape&&(k.fn||state!=Lk::Live)){leave();return;}
 const char c=letter(k);
 if(view==Home){
  if(c=='S'||enter){
   if(!Net::station||WiFi.status()!=WL_CONNECTED){toast("W FOR WI-FI");return;}
   if(fieldBusy()||Survey::running||Web::active()){toast("STOP ACTIVE JOB");return;}
   view=Host;return;
  }
  if(c=='C'||c=='R'||c=='G'||c=='N'||c=='W'||c=='D'||c=='Z'){
   leave();
   if(c=='D'||c=='Z')openCard(c=='D'?NH::DICTIONARY_CARD:NH::ZIGBEE_CARD);
   else openCard(uint8_t(c=='C'?NH::Mode::Wexp:c=='N'?NH::Mode::Nfc:c=='W'?NH::Mode::Network:NH::Mode::Radio));
   if(c=='G'||c=='R')radioPage=c=='G'?NH::RadioPage::Position:NH::RadioPage::Receive;
   return;
  }
  toast("ESC HOME / W WI-FI");return;
 }
 if(view==Session&&state==Lk::Live){
  if(wantHistory){ // ENTER runs it; any other key drops the offer and goes to the shell as usual
   wantHistory=false;invalidate();
   if(enter){static constexpr char ask[]="nh history\r";if(!Lk::sendKeys(ask,sizeof ask-1)){leave();toast("SSH INPUT STOPPED");}return;}
  }
  char data[4]{};size_t n=0;
  if(enter)data[n++]='\r';
  else if(k.del)data[n++]=127;
  else if(k.tab)data[n++]=9;
  else if(escape)data[n++]=27;
  else for(char v:k.word){
   if(k.fn){auto a=NH::arrowFor(v);if(a.dx||a.dy){data[0]=27;data[1]='[';data[2]=a.dx<0?'D':a.dx?'C':a.dy<0?'A':'B';n=3;}break;}
   if(n<sizeof data)data[n++]=k.ctrl?(v&31):v;
  }
  if(n&&!Lk::sendKeys(data,n)){leave();toast("SSH INPUT STOPPED");}
  Lk::wipe(data,sizeof data);return;
 }
 if(view==Session&&state==Lk::Verify){if(c=='Y')Lk::stage=Lk::Password;return;}
 if(view==Session&&state!=Lk::Password){if(state==Lk::Failed&&enter)leave();return;}
 if(k.del){if(len)edit[--len]=0;return;}
 if(enter){
  if(!len){toast("REQUIRED");return;}
  if(view==Host){memcpy(Lk::host,edit,len+1);view=User;}
  else if(view==User){memcpy(Lk::user,edit,len+1);view=Session;Lk::begin();}
  else{memcpy(Lk::secret,edit,len+1);Lk::stage=Lk::Authenticate;}
  clearEdit();return;
 }
 for(char v:k.word){
  if(len>=(view==Session?95u:23u)){toast("FIELD FULL");break;}
  if(v<32||v>126)continue;
  if(view!=Session&&!isalnum((unsigned char)v)&&v!='.'&&v!='-'&&v!='_')continue;
  edit[len++]=v;edit[len]=0;
 }
}
static void draw(){
 const auto state=Lk::stage.load();
 screen(0xd00+int(view)*16+int(state));
 if(view==Home){
  header("ADVian",Net::station&&WiFi.status()==WL_CONNECTED?"WI-FI":"OFFLINE");
  bar(0,"S  PI / SSH","ENTER");text(1,"C  C5       Z  ZIGBEE",SIGNAL);
  text(2,"R  LORA     G  GNSS");text(3,"N  NFC      D  DICT");
  footer("W","WI-FI","ESC","BACK");
 }else if(view==Host||view==User||state==Lk::Password){
  header(wantHistory?"C5 HISTORY":"ADVian","SSH");
  text(0,view==Host?"SSH HOST / IPv4":view==User?"USERNAME":"PASSWORD",VIOLET);
  char mask[24];memset(mask,'*',23);mask[len>23?23:len]=0;
  bar(1,len?(view==Session?mask:edit):"_");
  text(2,view==Session?"SESSION ONLY":"PORT 22",MUTED);
  footer("ENTER","NEXT","ESC","CANCEL");
 }else if(state==Lk::Verify){
  header("ADVian","HOST KEY");
  for(int i=0;i<3;++i){char part[21]{};memcpy(part,Lk::fingerprint+20*i,20);text(i,part,IVORY);}
  text(3,"CHECK HOST KEY",AMBER);footer("Y","MATCH","ESC","NO");
 }else if(state==Lk::Live){
  using namespace NH::Type;
  // The same console type and block cursor as the Terminal.
  for(unsigned i=0;i<4;++i)put(SmallTerm,LEFT,TERM_TOP+int(i)*TERM_H,rows[i],23,SIGNAL,BG);
  const unsigned at=x<23?x:22;const int cx=LEFT+int(at)*SmallTerm.w,cy=TERM_TOP+4*TERM_H; // the last row leaves the cursor its cell
  put(SmallTerm,LEFT,cy,rows[4],at,SIGNAL,BG);put(SmallTerm,cx+SmallTerm.w,cy,rows[4]+at+1,22-at,SIGNAL,BG);
  M5Cardputer.Display.fillRect(cx,cy,SmallTerm.w,TERM_H,BG);M5Cardputer.Display.fillRect(cx,cy,SmallTerm.w,SmallTerm.base+2,SIGNAL);if(rows[4][at]!=' ')put(SmallTerm,cx,cy,rows[4]+at,1,BG,SIGNAL,SmallTerm.base+2);
  if(wantHistory)footer("ENTER","RUN nh history");else footer("SSH","ADVian","Fn+ESC","EXIT");return;
 }else{
  header("ADVian","SSH");text(0,state==Lk::Failed?Lk::error:state==Lk::Dial?"CONNECTING":state==Lk::Authenticate?"SIGNING IN":"CLOSING",AMBER);footer("ESC","BACK");
 }
 done();
}
}

