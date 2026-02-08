#include "Assets.h"
#include <SDL2/SDL_image.h>
#include <cstdio>

SDL_Texture* loadTexture(SDL_Renderer* r, const std::string& path) {
  SDL_Surface* surf = IMG_Load(path.c_str());
  if (!surf) {
    std::printf("IMG_Load failed (%s): %s\n", path.c_str(), IMG_GetError());
    return nullptr;
  }
  SDL_Texture* tex = SDL_CreateTextureFromSurface(r, surf);
  SDL_FreeSurface(surf);
  if (!tex) {
    std::printf("SDL_CreateTextureFromSurface failed: %s\n", SDL_GetError());
  }
  return tex;
}

void drawTexture(SDL_Renderer* r, SDL_Texture* tex, const SDL_FRect& dst) {
  if (!tex) return;
  SDL_RenderCopyF(r, tex, nullptr, &dst);
}
