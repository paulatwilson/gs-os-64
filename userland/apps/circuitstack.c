/* Circuit Stack: falling circuit boards for the GS/OS 64 desktop. */
#include "gs.h"
#include "ink.h"
#include "toolbox.h"
#include "keyboard.h"

#define W 10
#define H 20
#define CELL 20
static u8 board[H][W], bag[7];
static int bag_at, piece, next_piece, rot, px, py, lines, score, clear_rows[H];
static int clearing, paused, over, fall_ms, anim, visitor_x, visitor_y, visitor_life;
static int visitor_kind, visitor_wait, visitor_walk, visitor_dir;
static tb_window *window;
static ink_font *font;
static const u16 shapes[7] = {0x00f0,0x0660,0x0270,0x0360,0x0630,0x0170,0x0470};
static const u32 normal[7] = {0x287e59,0x256d8c,0x835e96,0xb47736,0xa14d53,0x638638,0x5073a3};
static const u32 bright[7] = {0x30be73,0x269ecb,0xc181df,0xefa339,0xef6267,0x91c93b,0x669de8};
static u32 random32(void) { u32 n = 0; gs_random(&n, sizeof n); return n; }
static int take_piece(void) {
    if (bag_at >= 7) {
        for (int i=0;i<7;i++) bag[i]=(u8)i;
        for (int i=6;i>0;i--) { int j=(int)(random32()%(u32)(i+1)); u8 t=bag[i]; bag[i]=bag[j]; bag[j]=t; }
        bag_at=0;
    }
    return bag[bag_at++];
}
static bool cell(int p, int r, int x, int y) {
    for (int i=0;i<r;i++) { int t=x; x=y; y=3-t; }
    return (shapes[p] & (1u << (y*4+x))) != 0;
}
static bool fits(int p,int r,int x,int y) {
    for(int j=0;j<4;j++) for(int i=0;i<4;i++) if(cell(p,r,i,j)) {
        int a=x+i,b=y+j;
        if(a<0||a>=W||b>=H || (b>=0 && board[b][a])) return false;
    }
    return true;
}
static void spawn(void) {
    piece=next_piece; next_piece=take_piece(); rot=0; px=3; py=0;
    if(!fits(piece,rot,px,py)) over=1;
}
static void new_game(void) {
    memset(board,0,sizeof board); memset(clear_rows,0,sizeof clear_rows);
    bag_at=7; next_piece=take_piece(); lines=score=clearing=paused=over=fall_ms=anim=visitor_life=0; visitor_wait=1800; visitor_walk=0; spawn();
}
static void lock_piece(void) {
    for(int j=0;j<4;j++) for(int i=0;i<4;i++) if(cell(piece,rot,i,j)) {
        int x=px+i,y=py+j; if(y<0) { over=1; return; } board[y][x]=(u8)(piece+1);
    }
    int n=0;
    for(int y=0;y<H;y++) { int full=1; for(int x=0;x<W;x++) if(!board[y][x]) full=0; clear_rows[y]=full; n+=full; }
    if(n) { clearing=900; score += (n==1?100:n==2?300:n==3?500:800)*(1+lines/10); lines+=n; }
    else spawn();
}
static void finish_clear(void) {
    int dst=H-1;
    for(int y=H-1;y>=0;y--) if(!clear_rows[y]) { if(dst!=y) memcpy(board[dst],board[y],W); dst--; }
    while(dst>=0) memset(board[dst--],0,W);
    memset(clear_rows,0,sizeof clear_rows); spawn();
}
static void step(int dt) {
    if(paused || over) return;
    anim+=dt;
    if(visitor_life>0) {
        visitor_life-=dt;
        visitor_walk+=dt;
        if(visitor_walk>=450) {
            visitor_walk=0;
            int x=visitor_x+visitor_dir;
            if(x<0 || x>=W || !board[visitor_y][x]) visitor_dir=-visitor_dir;
            else visitor_x=x;
        }
        if(visitor_life<=0) visitor_wait=2000+(int)(random32()%3000);
    } else {
        visitor_wait-=dt;
        if(visitor_wait<=0) {
            int count=0;
            for(int y=0;y<H;y++) for(int x=0;x<W;x++) if(board[y][x]) count++;
            if(count) {
                int pick=(int)(random32()%(u32)count);
                for(int y=0;y<H;y++) for(int x=0;x<W;x++) if(board[y][x] && pick--==0) { visitor_x=x; visitor_y=y; }
                visitor_kind=(int)(random32()%4); visitor_dir=random32()%2?1:-1;
                visitor_life=5000; visitor_walk=0;
            } else visitor_wait=1000;
        }
    }
    if(clearing) { clearing-=dt; if(clearing<=0) { clearing=0; finish_clear(); } return; }
    fall_ms+=dt; int speed=850-(lines/10)*25; if(speed<350) speed=350;
    if(fall_ms>=speed) { fall_ms=0; if(fits(piece,rot,px,py+1)) py++; else lock_piece(); }
}
static void input(int k) {
    if(k=='p'||k=='P') { if(!over) paused=!paused; return; }
    if(over || paused || clearing) return;
    if(k==GS_KEY_LEFT && fits(piece,rot,px-1,py)) px--;
    else if(k==GS_KEY_RIGHT && fits(piece,rot,px+1,py)) px++;
    else if(k==GS_KEY_DOWN) { if(fits(piece,rot,px,py+1)) {py++; score++;} else lock_piece(); fall_ms=0; }
    else if(k==GS_KEY_UP || k=='x' || k=='X') {
        int r=(rot+1)%4;
        if(fits(piece,r,px,py)) rot=r;
        else if(fits(piece,r,px-1,py)) {rot=r;px--;}
        else if(fits(piece,r,px+1,py)) {rot=r;px++;}
        else if(fits(piece,r,px,py-1)) {rot=r;py--;}
    } else if(k==' ') { while(fits(piece,rot,px,py+1)) {py++;score+=2;} lock_piece(); fall_ms=0; }
}
/* Draw in a fixed logical space, scaled to fit any window or full screen. */
static float view_scale, view_x, view_y;
static void view_rect(ink_canvas *c,float x,float y,float w,float h,ink_colour col) { ink_rect(c,view_x+x*view_scale,view_y+y*view_scale,w*view_scale,h*view_scale,col); }
static void view_round(ink_canvas *c,float x,float y,float w,float h,float r,ink_colour col) { ink_round_rect(c,view_x+x*view_scale,view_y+y*view_scale,w*view_scale,h*view_scale,r*view_scale,col); }
static void view_circle(ink_canvas *c,float x,float y,float r,ink_colour col) { ink_circle(c,view_x+x*view_scale,view_y+y*view_scale,r*view_scale,col); }
static void text(ink_canvas *c,float x,float y,float size,const char *s,u32 colour) { if(font) ink_text(c,font,size*view_scale,view_x+x*view_scale,view_y+y*view_scale,s,INK_HEX(colour)); }
#define ink_rect view_rect
#define ink_round_rect view_round
#define ink_circle view_circle
static void tile(ink_canvas *c,int x,int y,int type,bool powered) {
    ink_colour base=INK_HEX(powered?bright[type]:normal[type]);
    ink_rect(c,x+1,y+1,18,18,base);
    ink_rect(c,x+3,y+3,14,1,INK_HEX(0xa2d5a8));
    ink_rect(c,x+3,y+15,14,1,INK_HEX(0x6fae8b));
    ink_rect(c,x+3,y+7,5,1,INK_HEX(0xb7d9ac)); ink_rect(c,x+12,y+12,5,1,INK_HEX(0xb7d9ac));
    ink_rect(c,x+8,y+6,5,8,INK_HEX(0x203936));
    for(int i=0;i<3;i++) { ink_rect(c,x+1,y+6+i*3,2,2,INK_HEX(0xe5bf4b)); ink_rect(c,x+17,y+6+i*3,2,2,INK_HEX(0xe5bf4b)); }
    ink_circle(c,x+5,y+12,1,INK_HEX(0xe5bf4b)); ink_circle(c,x+15,y+5,1,INK_HEX(0xe5bf4b));
}
static void creature(ink_canvas *c,int x,int y) {
    int wiggle=(anim/250)%2;
    ink_rect(c,x+2,y+12,2,3+wiggle,INK_HEX(0xe8dab3));
    ink_rect(c,x+10,y+12,2,4-wiggle,INK_HEX(0xe8dab3));
    if(visitor_kind==0) { /* A tiny floppy disk. */
        ink_round_rect(c,x,y,15,13,2,INK_HEX(0x709fe5));
        ink_rect(c,x+3,y+1,9,4,INK_HEX(0xdce5e7)); ink_rect(c,x+3,y+8,9,4,INK_HEX(0xf3e7bd));
    } else if(visitor_kind==1) { /* A cheerful monitor. */
        ink_round_rect(c,x,y,15,13,3,INK_HEX(0xe8dfc5));
        ink_round_rect(c,x+2,y+2,11,8,2,INK_HEX(0x79d9b2));
    } else if(visitor_kind==2) { /* A little chip with legs. */
        for(int i=0;i<3;i++) { ink_rect(c,x+2+i*4,y-2,2,17,INK_HEX(0xe8d6a2)); }
        ink_round_rect(c,x,y+1,15,11,3,INK_HEX(0x5d8dcb));
        ink_rect(c,x+3,y+3,9,7,INK_HEX(0x283d53));
    } else { /* A round robot. */
        ink_rect(c,x+7,y-3,1,4,INK_HEX(0xe8d6a2)); ink_circle(c,x+7,y-3,2,INK_HEX(0xf4cb57));
        ink_round_rect(c,x,y+1,15,12,5,INK_HEX(0xe7aa5f));
        ink_rect(c,x+2,y+4,11,5,INK_HEX(0x344f4c));
    }
    ink_circle(c,x+5,y+6,1,INK_HEX(0xffffff)); ink_circle(c,x+10,y+6,1,INK_HEX(0xffffff));
}
static void paint(ink_canvas *c) {
    float width=ink_width(c), height=ink_height(c);
    ink_fill(c,INK_HEX(0x2c2c38));
    view_scale=width/350.0f < height/420.0f ? width/350.0f : height/420.0f;
    view_x=(width-350.0f*view_scale)/2; view_y=(height-420.0f*view_scale)/2;
    int ox=4, oy=10;
    ink_round_rect(c,ox-5,oy-5,210,410,4,INK_HEX(0x565965));
    ink_rect(c,ox,oy,200,400,INK_HEX(0x102a25));
    for(int y=0;y<H;y++) for(int x=0;x<W;x++) {
        ink_rect(c,ox+x*CELL,oy+y*CELL,19,19,INK_HEX(0x17372e));
        if(board[y][x]) tile(c,ox+x*CELL,oy+y*CELL,board[y][x]-1,clearing && clear_rows[y]);
    }
    if(!over && !clearing) for(int y=0;y<4;y++) for(int x=0;x<4;x++) if(cell(piece,rot,x,y) && py+y>=0) tile(c,ox+(px+x)*CELL,oy+(py+y)*CELL,piece,false);
    if(clearing) for(int y=0;y<H;y++) if(clear_rows[y]) {
        int yy=oy+y*CELL;
        ink_rect(c,ox-3,yy-2,206,2,INK_HEX(0x4da77a)); ink_rect(c,ox-3,yy+20,206,2,INK_HEX(0x4da77a));
        ink_rect(c,ox-1,yy,202,1,INK_HEX(0xb1ffd0)); ink_rect(c,ox-1,yy+19,202,1,INK_HEX(0xb1ffd0));
        static const u32 leds[]={0xff6860,0x80f997,0x76cfff,0xffd567,0xe8a2ff};
        for(int x=0;x<W;x++) {
            if(x) {ink_circle(c,ox+x*CELL,yy+10,2,INK_HEX(0xd9e6df)); ink_circle(c,ox+x*CELL-1,yy+9,1,INK_HEX(0xffffff));}
            if(((anim/120+x*7)%13)<6) { int lx=ox+x*CELL+15,ly=yy+5+(x%2)*9; ink_circle(c,lx,ly,3,INK_HEX(0x162a23)); ink_circle(c,lx,ly,2,INK_HEX(leds[(x*3+anim/1300)%5])); ink_circle(c,lx-1,ly-1,1,INK_HEX(0xffffff)); }
        }
    }
    if(visitor_life>0 && board[visitor_y][visitor_x] && !(clearing && clear_rows[visitor_y])) creature(c,ox+visitor_x*CELL+2+(visitor_walk*3/450),oy+visitor_y*CELL+3);
    int sx=ox+220; char buf[40];
    for(int i=0;i<6;i++) ink_rect(c,sx+i*19,oy,19,3,ink_rainbow[i]);
    text(c,sx,oy+24,18,"CIRCUIT",0xf5f3ea); text(c,sx,oy+43,18,"STACK",0xf5f3ea);
    text(c,sx,oy+72,10,"SCORE",0xaaaaba); snprintf(buf,sizeof buf,"%d",score); text(c,sx,oy+94,19,buf,0xf3d279);
    text(c,sx,oy+119,10,"LINES",0xaaaaba); snprintf(buf,sizeof buf,"%d",lines); text(c,sx,oy+138,16,buf,0xffffff);
    text(c,sx+60,oy+119,10,"LEVEL",0xaaaaba); snprintf(buf,sizeof buf,"%d",1+lines/10); text(c,sx+60,oy+138,16,buf,0xffffff);
    text(c,sx,oy+169,10,"NEXT BOARD",0xaaaaba);
    for(int y=0;y<4;y++) for(int x=0;x<4;x++) if(cell(next_piece,0,x,y)) tile(c,sx+x*CELL,oy+178+y*CELL,next_piece,false);
    /* A friendly computer occasionally peeks in without covering the well. */
    if(!over && (anim % 18000) < 5000) {
        int cy=oy+263;
        ink_round_rect(c,sx+24,cy,65,50,7,INK_HEX(0xe7dfc8));
        ink_round_rect(c,sx+30,cy+5,53,30,5,INK_HEX(0x344f4c));
        ink_round_rect(c,sx+34,cy+9,45,22,4,INK_HEX(0x86c6a4));
        ink_circle(c,sx+47,cy+18,2,INK_HEX(0x223b36)); ink_circle(c,sx+66,cy+18,2,INK_HEX(0x223b36));
        ink_rect(c,sx+51,cy+24,12,1,INK_HEX(0x223b36));
        ink_circle(c,sx+77,cy+42,2,INK_HEX(0x61bb46));
        ink_rect(c,sx+38,cy+41,24,2,INK_HEX(0xa79e86));
        ink_rect(c,sx+35,cy+50,3,7,INK_HEX(0xe7dfc8)); ink_rect(c,sx+76,cy+50,3,7,INK_HEX(0xe7dfc8));
    }
    text(c,sx,oy+340,11,"Arrows: move",0xc6c6d0); text(c,sx,oy+355,11,"Up: rotate",0xc6c6d0);
    text(c,sx,oy+370,11,"Space: drop",0xc6c6d0); text(c,sx,oy+385,11,"P: pause",0xc6c6d0);
    if(paused || over) { ink_round_rect(c,ox+18,oy+165,164,62,6,INK_HEX(0x20232c)); text(c,ox+35,oy+192,16,over?"GAME OVER":"PAUSED",0xffffff); text(c,ox+35,oy+211,10,over?"Game > New Game":"Press P to resume",0xc8c8d4); }
    (void)height;
}
int main(void) {
    if(!tb_start()) return 1;
    if(!tb_has(TB_FEATURE_PICTURES)) { tb_end(); printf("Circuit Stack needs the desktop.\n"); return 1; }
    struct gs_volume_info volume; char path[240],why[80]; gs_volume(&volume);
    snprintf(path,sizeof path,"/%s/System/Fonts/Ada.64",volume.name); font=ink_open_font(path,why,sizeof why);
    window=tb_new_window("Circuit Stack",27,44,TB_WINDOW_CLOSE);
    if(!window) {tb_end();return 1;}
    tb_menu *game=tb_new_menu("Game"); if(!game) {tb_end();return 1;}
    int new_item=tb_add_item(game,"New Game",'N',0), pause_item=tb_add_item(game,"Pause",'P',0);
    tb_set_size_limits(window,20,34,0,0); tb_set_zoom_size(window,0,0);
    tb_set_menu_bar(window,&game,1); tb_set_painter(window,paint); new_game();
    int timer=tb_set_timer(40,true); if(!timer) {tb_end();return 1;}
    u64 last=gs_uptime(); tb_event e;
    while(tb_next_event(&e,TB_FOREVER)) {
        if(e.kind==TB_EVENT_CLOSE || e.kind==TB_EVENT_QUIT) break;
        if(e.kind==TB_EVENT_KEY) {input(GS_KEY_BASE(e.key));tb_redraw_window(window);}
        if(e.kind==TB_EVENT_MENU && e.menu==game) {if(e.item==new_item)new_game(); else if(e.item==pause_item)input('p');tb_redraw_window(window);}
        if(e.kind==TB_EVENT_TIMER && e.timer==timer) {u64 now=gs_uptime(); int dt=(int)(now-last);last=now;if(dt>100)dt=100;if(!tb_window_background(window))step(dt);tb_redraw_window(window);}
    }
    tb_end(); return 0;
}
