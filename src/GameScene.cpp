// src/GameScene.cpp
#include "GameScene.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>

#include "Game.h"
#include "Text.h" // drawTextCentered()

static float frand01() {
  return (float)std::rand() / (float)RAND_MAX;
}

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

  startLevel(0);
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
}

void GameScene::restartLevel() {
  startLevel(levelIndex);
}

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

    const int nextHuman = levelIndex + 2; // "begin level 2"
    const bool hasNext = nextHuman <= (int)levels.size();

    overlayText = hasNext
      ? ("Press ENTER to begin Level " + std::to_string(nextHuman))
      : "Press ENTER to restart";
  }
}

void GameScene::render(SDL_Renderer* ren) {
  int rw = 960, rh = 540;
  if (m_game) m_game->getRenderSize(rw, rh);

  SDL_SetRenderDrawColor(ren, 10, 12, 16, 255);
  SDL_RenderClear(ren);

  // ground
  SDL_SetRenderDrawColor(ren, 40, 45, 55, 255);
  SDL_FRect ground { 0.0f, groundY, (float)rw, (float)rh - groundY };
  SDL_RenderFillRectF(ren, &ground);

  // goal marker
  SDL_SetRenderDrawColor(ren, 190, 200, 220, 255);
  SDL_FRect goalRect { goalX - camX, groundY - 160.0f, 16.0f, 160.0f };
  SDL_RenderFillRectF(ren, &goalRect);

  // obstacles
  for (const auto& o : obstacles) {
    if (o.type == ObstacleType::JumpOver) SDL_SetRenderDrawColor(ren, 90, 180, 120, 255);
    else SDL_SetRenderDrawColor(ren, 90, 140, 200, 255);

    SDL_FRect r = o.rect;
    r.x -= camX;
    SDL_RenderFillRectF(ren, &r);
  }

  // bull
  SDL_SetRenderDrawColor(ren, 210, 70, 70, 255);
  SDL_FRect b = bull;
  b.x -= camX;
  SDL_RenderFillRectF(ren, &b);

  // player
  SDL_SetRenderDrawColor(ren, 220, 220, 220, 255);
  SDL_FRect p = player;
  p.x -= camX;
  SDL_RenderFillRectF(ren, &p);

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

    // message
    if (m_game && m_game->font() && !overlayText.empty()) {
      SDL_FRect msgBox { panel.x, panel.y, panel.w, panel.h };
      drawTextCentered(ren, m_game->font(), overlayText.c_str(), msgBox);
    }

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
  }
}
