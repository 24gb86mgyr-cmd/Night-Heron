#include "../src/Navigation.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace NH;
int main(){
 Navigation n;n.begin(100);assert(n.state(100)==Screen::Boot);assert(!n.acceptKey(15099));n.tick(15100);assert(n.state(15100)==Screen::Status);assert(n.mode()==Mode::Standalone);
 // Stage 4: Dictionary folded into Standalone (Fn+D overlay) -- Settings is now the last mode,
 // so wrapping backward from Standalone lands there instead.
 n.move(-1);assert(n.mode()==Mode::Settings);n.move(1);assert(n.mode()==Mode::Standalone);n.move(1);assert(n.mode()==Mode::Wexp);n.open();n.move(1);assert(n.mode()==Mode::Wexp);
 assert(n.state(75099)==Screen::Status);assert(n.state(75100)==Screen::Idle);assert(!n.acceptKey(75100));assert(n.state(75100)==Screen::Status&&n.inMode&&n.mode()==Mode::Wexp);assert(n.acceptKey(75101));n.home();assert(!n.inMode&&n.mode()==Mode::Wexp);
 n.begin(UINT32_MAX-999);n.tick(13999);assert(n.state(13999)==Screen::Boot);n.tick(14000);assert(n.state(14000)==Screen::Status);assert(n.state(74000)==Screen::Idle);
 // Grid is still 3 cols x 4 rows (12 cells); Stage 4 drops MODE_COUNT to 9 (Dictionary no longer
 // a mode), so cells 9/10/11 -- the whole last row -- are now skipped, one more than before:
 // a move that would land on any of them wraps to the next valid cell.
 // Stage 5: Console folded into Network, MODE_COUNT=8. Row 2 holds only slots 6 and 7; slots 8-11
 // are empty. Upward from slot 2 now skips empty slot 8 (and 11) and lands on 5.
 n.begin(0);n.direction(1,0);assert(n.selected==1);n.direction(0,1);assert(n.selected==4);n.direction(0,1);assert(n.selected==7);n.direction(0,1);assert(n.selected==1);n.direction(1,0);assert(n.selected==2);n.direction(0,-1);assert(n.selected==5);n.direction(0,1);assert(n.selected==2);n.direction(-1,0);assert(n.selected==1);n.open();n.direction(0,1);assert(n.selected==1);
 // Left/right wrap within the occupied part of a short row: from 7, RIGHT must go to 6, not to the
 // empty slot 8 (which would index past plates[]); from 6, LEFT goes to 7. Full rows still wrap 3 wide.
 n.begin(0);n.selected=7;n.direction(1,0);assert(n.selected==6);n.direction(-1,0);assert(n.selected==7);n.direction(-1,0);assert(n.selected==6);
 n.selected=2;n.direction(1,0);assert(n.selected==0);n.selected=0;n.direction(-1,0);assert(n.selected==2);
 // Down from slot 5 (column 2) skips empty 8 and 11 and wraps to 2.
 n.selected=5;n.direction(0,1);assert(n.selected==2);
 // Every reachable selection is a real mode, from every start, in every direction.
 for(unsigned start=0;start<MODE_COUNT;++start)for(int dx=-1;dx<=1;++dx)for(int dy=-1;dy<=1;++dy){if(dx&&dy)continue;n.begin(0);n.selected=uint8_t(start);for(int step=0;step<12;++step){n.direction(dx,dy);assert(n.selected<MODE_COUNT);}}
 // Specifically exercise the newly-invalid cell (r=3,c=0 / index 9, valid under the old
 // MODE_COUNT=10 but not now): moving down from index 6 must skip over it and wrap to index 0.
 n.begin(0);n.selected=6;n.direction(0,1);assert(n.selected==0);
 // Exercise the actual key decoder, not just the movement primitive.
 const char keys[]={';',':','.', '>',',','<','/','?'};
 const int xs[]={0,0,0,0,-1,-1,1,1}, ys[]={-1,-1,1,1,0,0,0,0};
 for(unsigned i=0;i<8;i++){auto a=arrowFor(keys[i]);assert(a.dx==xs[i]&&a.dy==ys[i]);n.home();n.selected=4;n.direction(a.dx,a.dy);assert(n.selected==4+xs[i]+3*ys[i]);}
 auto none=arrowFor('x');assert(!none.dx&&!none.dy);
 assert(MODE_COUNT==8&&!strcmp(cards[unsigned(Mode::Network)].title,"NETWORK")&&!strcmp(cards[unsigned(Mode::Settings)].title,"SETTINGS"));
 puts("Grid (8 modes, short-row wrap) and carousel wrapping, 15s boot, 60s idle, wake consumption, mode preservation and rollover passed");
}
