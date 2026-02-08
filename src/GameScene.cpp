#include "GameScene.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>

#include "Game.h"

static float frand01() {
  return (float)std::rand() / (float)RAND_MAX;
}

static float clampf(float v, float lo, float hi) {
  return (v < lo) ? lo : (v > hi) ? hi : v;
}

GameScene::GameScene(Game* game) : m_game(game) {
  std::srand((unsigned)std::time(nullptr));

  buildLevels();

  // Simple “person” (no face): rectangle
  player.w = 44.0f;
  player.h = 92.0f;
  player.x = 120.0f;
  player.y = groundY - player.h;

  // “Bull” (no face): rectangle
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

  generateObstacles(def);
}

void GameScene::restartLevel() {
  startLevel(levelIndex);
}

void GameScene::generateObstacles(const LevelDef& def) {
  obstacles.clear();
  obstacles.reserve(def.obstacleCount);

  float x = 520.0f; // start ahead of player
  for (int i = 0; i < def.obstacleCount; ++i) {
    float jitter = (frand01() - 0.5f) * 120.0f;
    x += def.obstacleSpacing + jitter;

    Obstacle o;
    bool makeDuck = (frand01() < 0.45f);

    if (makeDuck) {
      // overhead bar -> must duck under
      o.type = ObstacleType::DuckUnder;
      o.rect.w = 140.0f;
      o.rect.h = 24.0f;
      o.rect.x = x;
      o.rect.y = (groundY - 92.0f) + 22.0f;
    } else {
      // ground block -> can jump over OR stand on top (platform)
      o.type = ObstacleType::JumpOver;
      o.rect.w = 58.0f;
      o.rect.h = 48.0f;
      o.rect.x = x;
      o.rect.y = groundY - o.rect.h;
    }

    if (o.rect.x < def.length - 220.0f) {
      obstacles.push_back(o);
    }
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

void GameScene::update(float dt) {
  if (waitingForEnter) {
    jumpPressed = false;
    return;
  }

  // Save previous position for collision resolution
  const float prevX = player.x;
  const float prevY = player.y;
  const float prevBottom = prevY + player.h;

  applyInput();
  integrate(dt);

  // First resolve ground (world floor)
  resolveGround();

  // Then resolve standing on top of platform obstacles (JumpOver)
  // Only allow "landing" when falling
  if (vy >= 0.0f) {
    float bestTop = groundY;      // we want the highest surface we can land on (smallest top y)
    bool landedOnPlatform = false;

    const float newBottom = player.y + player.h;
    for (const auto& o : obstacles) {
      if (o.type != ObstacleType::JumpOver) continue;

      // broad X overlap
      const float px1 = player.x;
      const float px2 = player.x + player.w;
      const float ox1 = o.rect.x;
      const float ox2 = o.rect.x + o.rect.w;

      const bool overlapX = !(px2 <= ox1 || ox2 <= px1);
      if (!overlapX) continue;

      const float top = o.rect.y; // platform top
      // did we cross the platform top this frame?
      const bool wasAbove = prevBottom <= top + 0.5f;
      const bool nowBelowOrTouching = newBottom >= top;

      if (wasAbove && nowBelowOrTouching) {
        // candidate landing surface
        if (top < bestTop) {
          bestTop = top;
          landedOnPlatform = true;
        }
      }
    }

    if (landedOnPlatform) {
      player.y = bestTop - player.h;
      vy = 0.0f;
      onGround = true;
    }
  }

  // Handle overhead bars (DuckUnder):
  // If you're NOT ducking and you intersect, push the player down just below the bar (soft collision),
  // so it "bonks" you but doesn't restart the level.
  // (If you are ducking, ignore it.)
  if (!ducking) {
    for (const auto& o : obstacles) {
      if (o.type != ObstacleType::DuckUnder) continue;
      if (!intersects(player, o.rect)) continue;

      // Only resolve if your head is moving into the bar area from below
      const float barBottom = o.rect.y + o.rect.h;
      const float playerTop = player.y;
      if (playerTop < barBottom && playerTop > o.rect.y - 60.0f) {
        // push player down a bit (prevents "sticking" inside the bar)
        player.y = barBottom + 0.5f;
        // If that causes you to go below ground, clamp
        float floorY = groundY - player.h;
        if (player.y > floorY) player.y = floorY;
        // stop upward movement
        if (vy < 0.0f) vy = 0.0f;
      }
    }
  }

  // bull chase
  bull.x += bullSpeed * dt;

  // camera follow (use actual render size)
  int rw = 960, rh = 540;
  if (m_game) m_game->getRenderSize(rw, rh);

  float targetCam = player.x - (float)rw * 0.30f;
  camX = std::max(0.0f, targetCam);

  // Only loss condition:
  checkCaught();

  checkGoalReached();

  jumpPressed = false;
}

void GameScene::applyInput() {
  // duck (only when grounded)
  if (duckHeld && onGround) {
    if (!ducking) {
      ducking = true;
      float oldH = player.h;
      player.h = 56.0f;
      player.y += (oldH - player.h); // keep feet on ground/platform
    }
  } else {
    if (ducking) {
      ducking = false;
      float oldH = player.h;
      player.h = 92.0f;
      player.y -= (player.h - oldH);
      // don't force to world ground; resolveGround/platform will fix it
    }
  }

  // horizontal movement
  vx = 0.0f;
  if (leftHeld)  vx -= moveSpeed;
  if (rightHeld) vx += moveSpeed;

  // jump
  if (jumpPressed && onGround && !ducking) {
    vy = jumpVelocity;
    onGround = false;
  }
}

void GameScene::integrate(float dt) {
  vy += gravity * dt;

  player.x += vx * dt;
  player.y += vy * dt;

  if (player.x < 30.0f) player.x = 30.0f;
}

void GameScene::resolveGround() {
  float floorY = groundY - player.h;
  if (player.y >= floorY) {
    player.y = floorY;
    vy = 0.0f;
    onGround = true;
  } else {
    onGround = false;
  }

  // keep bull grounded
  bull.y = groundY - bull.h;
}

bool GameScene::intersects(const SDL_FRect& a, const SDL_FRect& b) const {
  return !(a.x + a.w <= b.x || b.x + b.w <= a.x ||
           a.y + a.h <= b.y || b.y + b.h <= a.y);
}

void GameScene::checkCaught() {
  // caught if bull overlaps OR gets "close enough" to your back
  if (intersects(bull, player) || (bull.x + bull.w) >= (player.x + 8.0f)) {
    restartLevel();
  }
}

// NOTE: checkObstacleHit() is intentionally NOT used anymore.
// Obstacles do not end the game.

void GameScene::checkGoalReached() {
  if (player.x >= goalX) {
    waitingForEnter = true;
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

  // overlay when waiting for Enter
  if (waitingForEnter) {
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 140);
    SDL_FRect overlay { 0.0f, 0.0f, (float)rw, (float)rh };
    SDL_RenderFillRectF(ren, &overlay);

    SDL_SetRenderDrawColor(ren, 240, 240, 240, 220);
    SDL_FRect panel { rw * 0.20f, rh * 0.35f, rw * 0.60f, rh * 0.30f };
    SDL_RenderFillRectF(ren, &panel);

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
  }
}
