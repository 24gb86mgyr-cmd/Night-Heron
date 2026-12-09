#include "../src/Terminal.h"
#include "../src/DeviceSettings.h"
#include "../src/PowerIntegrity.h"
#include <cassert>
#include <cstdio>
int main(){NH::UserSettings s;NH::DeviceSettings old;old.active=255;s.migrate(old);assert(s.brightness==10&&s.active()==255&&s.idle()==127);s.change(0,-1);assert(s.brightness==9);assert(s.valid());NH::UserAliases a;assert(a.set("HP","HEALTH"));assert(!a.set("C","HEALTH"));assert(!a.set("HP","ALIAS LIST"));assert(a.valid());char b[128]="HP";assert(a.resolve(b,sizeof b)&&!strcmp(b,"HEALTH"));assert(a.del("HP")&&a.valid());NH::KeyboardLine k;k.load("AB");k.left();k.add('C');assert(!strcmp(k.draft,"ACB"));k.del();assert(!strcmp(k.draft,"AB"));NH::Scrollback r;r.append("test",true);assert(r.isInput(0));NH::PowerMonitor p;p.sample(3200);p.sample(3050);assert(!p.allow());for(int i=0;i<10;i++)p.sample(3200);assert(p.allow()&&p.interventions==1);NH::FaultRing f;for(int i=0;i<70;i++)f.add(i,1,3200,i);assert(f.count==64&&f.dropped==6&&f.at(0).seq==7);puts("PASS refinement: settings migration, aliases, cursor, colored scrollback, power guard and fault ring");}
