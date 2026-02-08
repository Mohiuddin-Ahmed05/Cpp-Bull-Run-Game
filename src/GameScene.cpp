// src/GameScene.cpp
#include "GameScene.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include <string>

#include <SDL2/SDL_image.h>

#include "Game.h"
#include "Text.h" // drawTextCentered()

// ===================== Sprite sheet config =====================
// Edit these to match your sprite sheets.
// Frame count is frames across (single-row sheet).
static constexpr int PLAYER_FRAMES_RUN  = 6;
static constexpr int PLAYER_FRAMES_JUMP = 1;
static constexpr int PLAYER_FRAMES_DUCK = 1;

// If you don't have separate rows for states, keep all = run row.
// This sample assumes a 3-row sheet:
//   Row 0: run frames (PLAYER_FRAMES_RUN)
//   Row 1: jump frame(s)
//   Row 2: duck frame(s)
static constexpr int PLAYER_ROW_RUN  = 0;
static constexpr int PLAYER_ROW_JUMP = 1;
static constexpr int PLAYER_ROW_DUCK = 2;

// Frame pixel size on the sprite sheet (source rect size)
static constexpr int PLAYER_SRC_W = 64;
static constexpr int PLAYER_SRC_H = 96;

static constexpr int BULL_FRAMES_RUN = 6;
static constexpr int BULL_ROW_RUN    = 0;
static constexpr int BULL_SRC_W      = 96;
static constexpr int BULL_SRC_H      = 64;

// animation speeds
static constexpr float PLAYER_RUN_FPS = 12.0f;
static constexpr float BULL_RUN_FPS   = 10.0f;

// ===============================================================

static float frand01() { return (float)std::rand() / (float)RAND_MAX; }

static bool AABB(const SDL_FRect& a, const SDL_FRect& b) {
  return !(a.x + a.w <= b.x || b.x + b.w <= a.x ||
           a.y + a.h <= b.y || b.y + b.h <= a.y);
}

// Solid rules:
// - JumpOver blocks always.
// - DuckUnder blocks only when NOT ducking.
static bool isSolidForPlayer(const Obstacle& o, bool ducking) {
  if (o.type == ObstacleType::JumpOver) return true;
  if (o.type == ObstacleType::DuckUnder) return !ducking;
  return true;
}

static SDL_Texture* loadTexture(SDL_Renderer* r, const char* path) {
  if (!r || !path) return nullptr;
  SDL_Surface* surf = IMG_Load(path);
  if (!surf) {
    std::printf("IMG_Load failed (%s): %s\n", path, IMG_GetError());
    return nullptr;
  }
  SDL_Texture* tex = SDL_CreateTextureFromSurface(r, surf);
  SDL_FreeSurface(surf);
  if (!tex) std::printf("CreateTexture failed (%s): %s\n", path, SDL_GetError());
  return tex;
}

static void destroyTex(SDL_Texture*& t) {
  if (t) { SDL_DestroyTexture(t); t = nullptr; }
}

static void drawSheetFrame(SDL_Renderer* r,
                           SDL_Texture* sheet,
                           int frameIndex,
                           int rowIndex,
                           int frameW,
                           int frameH,
                           const SDL_FRect& dst,
                           bool flipX) {
  if (!r || !sheet) return;

  SDL_Rect src;
  src.x = frameIndex * frameW;
  src.y = rowIndex * frameH;
  src.w = frameW;
  src.h = frameH;

  SDL_Rect d;
  d.x = (int)dst.x;
  d.y = (int)dst.y;
  d.w = (int)dst.w;
  d.h = (int)dst.h;

  SDL_RendererFlip flip = flipX ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
  SDL_RenderCopyEx(r, sheet, &src, &d, 0.0, nullptr, flip);
}

GameScene::GameScene(Game* game) : m_game(game) {
  std::srand((unsigned)std::time(nullptr));
  buildLevels();

  // Player (no face)
  player.w = 44.0f;
  player.h = 92.0f;
  player.x = 120.0f;
  player.y = groundY - player.h;

  // Bull (no face)
  bull.w = 86.0f;
  bull.h = 62.0f;

  // ---- load textures (sprite sheets) ----
  // If these fail, game still runs (it will fallback to rectangles).
  texPlayerSheet = loadTexture(m_game->renderer(), "assets/sprites/player_sheet.png");
  texBullSheet   = loadTexture(m_game->renderer(), "assets/sprites/bull_sheet.png");

  texBlock = loadTexture(m_game->renderer(), "assets/sprites/block.png");
  texBar   = loadTexture(m_game->renderer(), "assets/sprites/bar.png");
  texBg    = loadTexture(m_game->renderer(), "assets/sprites/bg.png");

  // animation state
  playerAnimT = 0.0f;
  bullAnimT = 0.0f;

  startLevel(0);
}

GameScene::~GameScene() {
  destroyTex(texPlayerSheet);
  destroyTex(texBullSheet);
  destroyTex(texBlock);
  destroyTex(texBar);
  destroyTex(texBg);
}

void GameScene::buildLevels() {
  levels.clear();
  levels.reserve(10);

  for (int i = 0; i < 10; ++i) {
    LevelDef d;
    d.length = 3200.0f + i * 450.0f;
    d.bullSpeedBonus = i * 18.0f;
    d.obstacleCount = 10 + i * 2;
    d.obstacleSpacing = std::max(170.0f, 270.0f - i * 9.0f);
    levels.push_back(d);
  }
}

void GameScene::startLevel(int idx) {
  levelIndex = std::clamp(idx, 0, (int)levels.size() - 1);
  waitingForEnter = false;

  const LevelDef& def = levels[levelIndex];
  goalX = def.length;

  // reset player
  player.x = 120.0f;
  player.h = 92.0f;
  player.y = groundY - player.h;
  vx = 0.0f;
  vy = 0.0f;
  onGround = true;
  ducking = false;

  // reset bull behind player
  bull.x = player.x - 260.0f;
  bull.y = groundY - bull.h;
  bullSpeed = bullBaseSpeed + def.bullSpeedBonus;

  // camera
  camX = 0.0f;

  // obstacles
  generateObstacles(def);

  // HUD strings
  hudLevelText = "Level " + std::to_string(levelIndex + 1) + " / " + std::to_string((int)levels.size());
  overlayText.clear();

  // reset anim timers
  playerAnimT = 0.0f;
  bullAnimT = 0.0f;
}

void GameScene::restartLevel() { startLevel(levelIndex); }

void GameScene::generateObstacles(const LevelDef& def) {
  obstacles.clear();
  obstacles.reserve(def.obstacleCount);

  float x = 520.0f;
  for (int i = 0; i < def.obstacleCount; ++i) {
    float jitter = (frand01() - 0.5f) * 120.0f;
    x += def.obstacleSpacing + jitter;

    Obstacle o;
    bool makeDuck = (frand01() < 0.45f);

    if (makeDuck) {
      // overhead bar
      o.type = ObstacleType::DuckUnder;
      o.rect.w = 140.0f;
      o.rect.h = 24.0f;
      o.rect.x = x;
      o.rect.y = (groundY - 92.0f) + 22.0f;
    } else {
      // ground block (solid)
      o.type = ObstacleType::JumpOver;
      o.rect.w = 58.0f;
      o.rect.h = 48.0f;
      o.rect.x = x;
      o.rect.y = groundY - o.rect.h;
    }

    if (o.rect.x < def.length - 220.0f) obstacles.push_back(o);
  }
}

void GameScene::handleEvent(const SDL_Event& e) {
  if (e.type == SDL_KEYDOWN && !e.key.repeat) {
    switch (e.key.keysym.sym) {
      case SDLK_LEFT:  leftHeld = true; break;
      case SDLK_a:     leftHeld = true; break;

      case SDLK_RIGHT: rightHeld = true; break;
      case SDLK_d:     rightHeld = true; break;

      case SDLK_DOWN:  duckHeld = true; break;
      case SDLK_s:     duckHeld = true; break;

      case SDLK_UP:    jumpPressed = true; break;
      case SDLK_w:     jumpPressed = true; break;
      case SDLK_SPACE: jumpPressed = true; break;

      case SDLK_RETURN:
        if (waitingForEnter) {
          int next = levelIndex + 1;
          if (next >= (int)levels.size()) startLevel(0);
          else startLevel(next);
        }
        break;

      default: break;
    }
  }

  if (e.type == SDL_KEYUP) {
    switch (e.key.keysym.sym) {
      case SDLK_LEFT:  leftHeld = false; break;
      case SDLK_a:     leftHeld = false; break;

      case SDLK_RIGHT: rightHeld = false; break;
      case SDLK_d:     rightHeld = false; break;

      case SDLK_DOWN:  duckHeld = false; break;
      case SDLK_s:     duckHeld = false; break;

      default: break;
    }
  }
}

void GameScene::applyInput() {
  // horizontal
  vx = 0.0f;
  if (leftHeld)  vx -= moveSpeed;
  if (rightHeld) vx += moveSpeed;

  // duck (only grounded)
  if (duckHeld && onGround) {
    if (!ducking) {
      ducking = true;
      float oldH = player.h;
      player.h = 56.0f;
      player.y += (oldH - player.h);
    }
  } else {
    if (ducking) {
      // stand up only if not colliding when standing
      float oldH = player.h;
      float newH = 92.0f;

      SDL_FRect test = player;
      test.y -= (newH - oldH);
      test.h = newH;

      bool blocked = false;
      for (const auto& o : obstacles) {
        if (!isSolidForPlayer(o, /*ducking=*/false)) continue;
        if (AABB(test, o.rect)) { blocked = true; break; }
      }

      if (!blocked) {
        ducking = false;
        player.h = newH;
        player.y = test.y;
      }
    }
  }

  // jump
  if (jumpPressed && onGround && !ducking) {
    vy = jumpVelocity;
    onGround = false;
  }
}

void GameScene::update(float dt) {
  if (waitingForEnter) {
    jumpPressed = false;
    return;
  }

  applyInput();

  // advance animations
  playerAnimT += dt;
  bullAnimT += dt;

  // gravity
  vy += gravity * dt;

  // Previous vertical state for crossing checks
  const float prevY = player.y;
  const float prevBottom = prevY + player.h;

  // 1) Move X, resolve X collisions
  player.x += vx * dt;
  if (player.x < 30.0f) player.x = 30.0f;

  if (vx != 0.0f) {
    for (const auto& o : obstacles) {
      if (!isSolidForPlayer(o, ducking)) continue;
      if (!AABB(player, o.rect)) continue;

      if (vx > 0.0f) player.x = o.rect.x - player.w;
      else           player.x = o.rect.x + o.rect.w;
    }
  }

  // 2) Move Y, resolve Y collisions
  player.y += vy * dt;
  onGround = false;

  for (const auto& o : obstacles) {
    if (!isSolidForPlayer(o, ducking)) continue;
    if (!AABB(player, o.rect)) continue;

    const float oTop = o.rect.y;
    const float oBottom = o.rect.y + o.rect.h;

    const float pTop = player.y;
    const float pBottom = player.y + player.h;

    if (vy > 0.0f) {
      // falling -> land on top
      if (prevBottom <= oTop + 0.5f && pBottom >= oTop) {
        player.y = oTop - player.h;
        vy = 0.0f;
        onGround = true;
      }
    } else if (vy < 0.0f) {
      // rising -> bonk underside
      if (prevY >= oBottom - 0.5f && pTop <= oBottom) {
        player.y = oBottom;
        vy = 0.0f;
      }
    } else {
      // vy == 0, overlapping: prefer standing if we were above
      if (prevBottom <= oTop + 2.0f) {
        player.y = oTop - player.h;
        onGround = true;
      } else {
        player.y = oBottom;
      }
    }
  }

  // 3) World ground
  float floorY = groundY - player.h;
  if (player.y >= floorY) {
    player.y = floorY;
    vy = 0.0f;
    onGround = true;
  }

  // bull chase
  bull.x += bullSpeed * dt;
  bull.y = groundY - bull.h;

  // camera follow
  int rw = 960, rh = 540;
  if (m_game) m_game->getRenderSize(rw, rh);
  float targetCam = player.x - (float)rw * 0.30f;
  camX = std::max(0.0f, targetCam);

  // conditions
  checkCaught();
  checkGoalReached();

  jumpPressed = false;
}

bool GameScene::intersects(const SDL_FRect& a, const SDL_FRect& b) const {
  return AABB(a, b);
}

void GameScene::checkCaught() {
  if (intersects(bull, player) || (bull.x + bull.w) >= (player.x + 8.0f)) {
    restartLevel();
  }
}

void GameScene::checkGoalReached() {
  if (player.x >= goalX && !waitingForEnter) {
    waitingForEnter = true;

    const int nextHuman = levelIndex + 2;
    const bool hasNext = nextHuman <= (int)levels.size();

    overlayText = hasNext
      ? ("Press ENTER to begin Level " + std::to_string(nextHuman))
      : "Press ENTER to restart";
  }
}

void GameScene::render(SDL_Renderer* ren) {
  int rw = 960, rh = 540;
  if (m_game) m_game->getRenderSize(rw, rh);

  // background
  SDL_SetRenderDrawColor(ren, 10, 12, 16, 255);
  SDL_RenderClear(ren);

  if (texBg) {
    SDL_FRect bgDst { 0.0f, 0.0f, (float)rw, (float)rh };
    SDL_Rect d { 0, 0, rw, rh };
    SDL_RenderCopy(ren, texBg, nullptr, &d);
  }

  // ground (still draw a floor band)
  SDL_SetRenderDrawColor(ren, 40, 45, 55, 255);
  SDL_FRect ground { 0.0f, groundY, (float)rw, (float)rh - groundY };
  SDL_RenderFillRectF(ren, &ground);

  // goal marker
  SDL_SetRenderDrawColor(ren, 190, 200, 220, 255);
  SDL_FRect goalRect { goalX - camX, groundY - 160.0f, 16.0f, 160.0f };
  SDL_RenderFillRectF(ren, &goalRect);

  // obstacles (texture fallback to rect)
  for (const auto& o : obstacles) {
    SDL_FRect r = o.rect;
    r.x -= camX;

    if (o.type == ObstacleType::JumpOver) {
      if (texBlock) {
        SDL_Rect d { (int)r.x, (int)r.y, (int)r.w, (int)r.h };
        SDL_RenderCopy(ren, texBlock, nullptr, &d);
      } else {
        SDL_SetRenderDrawColor(ren, 90, 180, 120, 255);
        SDL_RenderFillRectF(ren, &r);
      }
    } else {
      if (texBar) {
        SDL_Rect d { (int)r.x, (int)r.y, (int)r.w, (int)r.h };
        SDL_RenderCopy(ren, texBar, nullptr, &d);
      } else {
        SDL_SetRenderDrawColor(ren, 90, 140, 200, 255);
        SDL_RenderFillRectF(ren, &r);
      }
    }
  }

  // bull (sprite sheet)
  {
    SDL_FRect b = bull;
    b.x -= camX;

    if (texBullSheet) {
      int frame = (int)(bullAnimT * BULL_RUN_FPS) % std::max(1, BULL_FRAMES_RUN);
      // scale to collider size (bull.w/h)
      SDL_FRect dst { b.x, b.y, b.w, b.h };
      drawSheetFrame(ren, texBullSheet, frame, BULL_ROW_RUN, BULL_SRC_W, BULL_SRC_H, dst, /*flipX=*/false);
    } else {
      SDL_SetRenderDrawColor(ren, 210, 70, 70, 255);
      SDL_RenderFillRectF(ren, &b);
    }
  }

  // player (sprite sheet state: run/jump/duck)
  {
    SDL_FRect p = player;
    p.x -= camX;

    if (texPlayerSheet) {
      int row = PLAYER_ROW_RUN;
      int frames = PLAYER_FRAMES_RUN;

      if (!onGround) { row = PLAYER_ROW_JUMP; frames = std::max(1, PLAYER_FRAMES_JUMP); }
      else if (ducking) { row = PLAYER_ROW_DUCK; frames = std::max(1, PLAYER_FRAMES_DUCK); }

      // If standing still, freeze on first run frame
      int frame = 0;
      if (frames > 1) {
        if (std::abs(vx) > 1.0f) frame = (int)(playerAnimT * PLAYER_RUN_FPS) % frames;
        else frame = 0;
      }

      SDL_FRect dst { p.x, p.y, p.w, p.h };
      bool flip = (vx < 0.0f);
      drawSheetFrame(ren, texPlayerSheet, frame, row, PLAYER_SRC_W, PLAYER_SRC_H, dst, flip);
    } else {
      SDL_SetRenderDrawColor(ren, 220, 220, 220, 255);
      SDL_RenderFillRectF(ren, &p);
    }
  }

  // progress bar
  float t = std::clamp(player.x / std::max(1.0f, goalX), 0.0f, 1.0f);
  SDL_SetRenderDrawColor(ren, 120, 160, 240, 255);
  SDL_FRect bar { 20.0f, 20.0f, (rw - 40.0f) * t, 10.0f };
  SDL_RenderFillRectF(ren, &bar);

  // HUD: current level label
  if (m_game && m_game->font()) {
    SDL_FRect hudBox { 20.0f, 44.0f, 260.0f, 34.0f };
    drawTextCentered(ren, m_game->font(), hudLevelText.c_str(), hudBox);
  }

  // overlay when waiting for Enter
  if (waitingForEnter) {
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 140);
    SDL_FRect overlay { 0.0f, 0.0f, (float)rw, (float)rh };
    SDL_RenderFillRectF(ren, &overlay);

    SDL_SetRenderDrawColor(ren, 240, 240, 240, 220);
    SDL_FRect panel { rw * 0.20f, rh * 0.35f, rw * 0.60f, rh * 0.30f };
    SDL_RenderFillRectF(ren, &panel);

    if (m_game && m_game->font() && !overlayText.empty()) {
      SDL_FRect msgBox { panel.x, panel.y, panel.w, panel.h };
      drawTextCentered(ren, m_game->font(), overlayText.c_str(), msgBox);
    }

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
  }
}
