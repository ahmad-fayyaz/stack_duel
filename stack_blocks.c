
//#link "title.s"
#include <stdlib.h>
#include <string.h>

#include <stdlib.h>
#include <string.h>

// include NESLIB header
#include "neslib.h"

// include CC65 NES Header (PPU)
#include <nes.h>

// link the pattern table into CHR ROM
//#link "chr_generic.s"

// BCD arithmetic support
#include "bcd.h"
//#link "bcd.c"

// VRAM update buffer
#include "vrambuf.h"
//#link "vrambuf.c"

#include "apu.h"
//#link "apu.c"

extern const byte title_pal[16]; 
extern const byte title_rle[];
extern const byte game_bg[1024];
//#link "game_bg.s"

#define TILE_BG_BG 0x80
#define TILE_BG_TOP 0x81
#define TILE_BG_MID 0x82 
#define TILE_BG_DARK 0x83
#define TILE_TOP_BG 0x84
#define TILE_TOP_TOP 0x85
#define TILE_TOP_MID 0x86
#define TILE_TOP_DARK 0x87
#define TILE_MID_BG 0x88
#define TILE_MID_TOP 0x89
#define TILE_MID_MID 0x8A
#define TILE_MID_DARK 0x8B
#define TILE_DARK_BG 0x8C
#define TILE_DARK_TOP 0x8D
#define TILE_DARK_MID 0x8E
#define TILE_DARK_DARK 0x8F

#define TILE_0 0x30

#define STATE_TITLE 0
#define STATE_PLAYING 1
#define STATE_PAUSED 2
#define STATE_OVER 3

#define MIN_DELAY 3
#define MAX_DELAY 6
#define WIN_SCORE 20

#define BG 0
#define TOP 1
#define MID 2
#define DARK 3

#define BASE_ROW_LOCATION 26
#define MAX_LAYERS 32


//#link "title.s"
byte game_state;

byte tower_col[2][MAX_LAYERS];
byte tower_w[2][MAX_LAYERS];
byte tower_n[2];

byte move_col[2];
sbyte move_dir[2];
byte move_timer[2];
byte move_delay[2];


byte winner;
byte score[2];


byte upper[MAX_LAYERS];
byte lower[MAX_LAYERS];
byte row_tiles[MAX_LAYERS];

/*{pal:"nes",layout:"nes"}*/
const char PALETTE[32] = { 
  0x0F,			// screen color

  0x29,0x19,0x08,0x00,	// background palette 0
  0x33,0x24,0x14,0x00,	// background palette 1
  0x00,0x10,0x20,0x00,	// background palette 2
  0x06,0x16,0x26,0x00,   // background palette 3

  0x16,0x35,0x24,0x00,	// sprite palette 0
  0x00,0x37,0x25,0x00,	// sprite palette 1
  0x0D,0x2D,0x3A,0x00,	// sprite palette 2
  0x0D,0x27,0x2A	// sprite palette 3
};

// copied and edited from attributes.c in 8bitworkshop's Attributes tutorial
// attribute table in PRG ROM
const char ATTRIBUTE_TABLE[0x40] = {
  0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, // rows 0-3
  0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, // rows 4-7
  0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, // rows 8-11
  0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, // rows 12-15
  0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, // rows 16-19
  0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, // rows 20-23
  0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, // rows 24-27
  0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55  // rows 28-29
};

void fade_in() {
  byte vb;
  for (vb=0; vb<=4; vb++) {
    // set virtual bright value
    pal_bright(vb);

//#link "game_bg.s"
    // wait for 4/60 sec
    ppu_wait_frame();
    ppu_wait_frame();
    ppu_wait_frame();
    ppu_wait_frame();
  }
}


// copied from title screen tutorial in 8bitworkshop
void show_title_screen(const byte* pal, const byte* rle) {
  // disable rendering
  ppu_off();
  // set palette, virtual bright to 0 (total black)
  pal_bg(pal);
  pal_bright(0);
  // unpack nametable into the VRAM
  vram_adr(0x2000);
  vram_unrle(rle);
  // enable rendering
  ppu_on_all();
  // fade in from black
  fade_in();
}

void enter_title(void) {
  vrambuf_clear();
  show_title_screen(title_pal, title_rle);
  game_state = STATE_TITLE;
}

void slab_top(byte col, byte w) {
  byte i;
  lower[col] = TOP;     // first slant
  for (i = 1; i < w; i++) {     // full color tiles
    upper[col + i] = TOP;
    lower[col + i] = TOP;
  }
  upper[col + w] = TOP;         // end slant
  lower[col + w] = DARK;
}

void slab_front(byte col, byte w) {
  byte i;
  for (i = 0; i < w; i++) {     // full color tiles
    upper[col + i] = MID;
    lower[col + i] = MID;
  }
  upper[col+w] = DARK;  // end slant 
}

void make_row(byte row) {
  byte player, layer, col;
  byte i;
  byte w;
  
  for (i = 0; i < 32; i++) {
    upper[i] = BG;
    lower[i] = BG;
  }

  for (player = 0; player < 2; player++) {      // looping for player 0 or 1
    for (layer = 0; layer <= tower_n[player]; layer++) {         // looping from the bottom
      if (layer == tower_n[player]) {
        col = player * 16 + move_col[player];     // move col for player 1 
        w = tower_w[player][layer - 1];
      } else {
        col = player * 16 + tower_col[player][layer];     // move col for player 1 
        w = tower_w[player][layer];
      }
      

      if (BASE_ROW_LOCATION - layer == row + 1) {
        slab_top(col, w);
      }

      if (BASE_ROW_LOCATION - layer == row) {
        slab_front(col, w);
      }
    }
  }
  for (col = 0; col < 32; col++) {
    if (upper[col] == BG && lower[col] == BG) {
      row_tiles[col] = game_bg[row*32 + col];
    } else {
      row_tiles[col] = 0x80 + upper[col] * 4 + lower[col];
    }
  }
}

void move_slab(byte player) {
  byte w = tower_w[player][tower_n[player] - 1];
  if (move_dir[player] == 1 && move_col[player] + w >= 15) {
    move_dir[player] = -1;
  }
  if (move_dir[player] == -1 && move_col[player] == 0) {
    move_dir[player] = 1;
  }
  move_col[player] += move_dir[player];
}

void redraw_slab(byte player) {
  byte front_row = BASE_ROW_LOCATION - tower_n[player];
  make_row(front_row - 1);
  vrambuf_put(NTADR_A(player * 16, front_row - 1), (char*)row_tiles + player * 16, 16);
  make_row(front_row);                                  
  vrambuf_put(NTADR_A(player * 16, front_row), (char*)row_tiles + player * 16, 16);
}

void redraw_rows(byte player, byte top, byte bottom) {
  byte row; 
  for (row = top; row <= bottom; row++) {
    make_row(row);
    vrambuf_put(NTADR_A(player * 16, row), (char*)row_tiles + player * 16, 16);
  }
}

void show_score(byte player) {
  char digits[2];
  digits[0] = TILE_0 + score[player] / 10;
  digits[1] = TILE_0 + score[player] % 10;
  vrambuf_put(NTADR_A(player * 16 + 4, 1), digits, 2);
}


unsigned char rand_range(unsigned char min, unsigned char max) {
    return (rand8() % (max - min + 1)) + min;
}

void random_speed(byte player) {
  move_delay[player] = rand_range(MIN_DELAY, MAX_DELAY);
}


void drop_slab(byte player) {
  byte top = tower_n[player] - 1;
  byte w = tower_w[player][top];
  byte front_row = BASE_ROW_LOCATION - tower_n[player];

  byte left, right;

  left = move_col[player];
  if (tower_col[player][top] > left) {
    left = tower_col[player][top];
    
  }
  right = move_col[player] + w; 

  if (tower_col[player][top] + w < right) {
    right = tower_col[player][top] + w;
  }

  if (right <= left) {
    winner = 2 - player;
    return;
  }

  tower_col[player][tower_n[player]] = left;
  tower_w[player][tower_n[player]] = right - left;
  tower_n[player]++;
  score[player]++;
  show_score(player);

  if (score[player] == WIN_SCORE) {
    winner = player + 1;
  }

  move_col[player] = 0;
  move_dir[player] = 1;
  random_speed(player);

  redraw_rows(player, front_row - 2, front_row);
  vrambuf_flush();
}

// setup PPU and tables
void setup_graphics() {
  // clear sprites
  oam_clear();
  // set palette colors
  pal_all(PALETTE);
}

void draw_screen(void) {
  byte row;
  ppu_off();
  vram_adr(NAMETABLE_A);
  vram_write(game_bg, 1024);
  vram_adr(NTADR_A(1, 1));  vram_write("P1 00", 5);
  vram_adr(NTADR_A(17, 1)); vram_write("P2 00", 5);
  for (row = 4; row < 30; row++) {
    make_row(row);
    vram_adr(NTADR_A(0, row));
    vram_write(row_tiles, 32);
  }
  ppu_on_all();
}

void new_game(void) {
  byte player;
  for (player = 0; player < 2; player++) {
    tower_col[player][0] = 4;   // base slab: column 4, 8 wide
    tower_w[player][0] = 8;
    tower_n[player] = 1;
    move_col[player] = 0;       // first moving slab starts at the left
    move_dir[player] = 1;
    score[player] = 0;
    move_timer[player] = 0;
    random_speed(player);
  }
  winner = 0;
  vrambuf_clear();      // throw away anything still queued
  draw_screen();
}

void enter_playing(void) {
  new_game();
  game_state = STATE_PLAYING;
}

void enter_over(void) {
  if (winner == 1) {
    vrambuf_put(NTADR_A(9, 6), "PLAYER 1 WINS", 13);
  } else {
    vrambuf_put(NTADR_A(9, 6), "PLAYER 2 WINS", 13);
  }
  vrambuf_put(NTADR_A(10, 10), "PRESS START", 11);
  game_state = STATE_OVER;
}

void update_title(byte pressed) {
  if (pressed & PAD_START) {
    enter_playing();
  }
}

void update_playing(byte pressed0, byte pressed1) {
  byte player;
  if ((pressed0 | pressed1) & PAD_START) {      // pause
    vrambuf_put(NTADR_A(13, 2), "PAUSED", 6);
    game_state = STATE_PAUSED;
    return;
  }
  if (pressed0 & PAD_A) drop_slab(0); 
  if (pressed1 & PAD_A) drop_slab(1); 

  if (winner) {
    enter_over();
    return;
  }

  for (player = 0; player < 2; player++) {
    move_timer[player]++;
    if (move_timer[player] >= move_delay[player]) {
      move_timer[player] = 0;
      move_slab(player);
      redraw_slab(player);
    }
  }
}

void update_paused(byte pressed) {
  if (pressed & PAD_START) {
    vrambuf_put(NTADR_A(13, 2), "      ", 6);   // erase "PAUSED"
    game_state = STATE_PLAYING;
  }
}

void update_over(byte pressed) {
  if (pressed & PAD_START) {
    enter_title();
  }
}

void main(void)
{
  byte pressed0;
  byte pressed1;
  
  setup_graphics();
  vrambuf_clear();
  set_vram_update(updbuf);
  enter_title();
  // infinite loop
  while(1) {
    pressed0 = pad_trigger(0);
    pressed1 = pad_trigger(1);

    if (game_state == STATE_TITLE) {
      update_title(pressed0 | pressed1);
    } else if (game_state == STATE_PLAYING) {
      update_playing(pressed0, pressed1);
    } else if (game_state == STATE_PAUSED) {
      update_paused(pressed0 | pressed1);
    } else if (game_state == STATE_OVER) {
      update_over(pressed0 | pressed1);
    }
    
    
    vrambuf_flush();
  }
}
