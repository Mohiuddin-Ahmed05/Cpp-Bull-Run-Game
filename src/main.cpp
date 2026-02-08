// src/main.cpp
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <cstdio>
#include <SDL2/SDL_image.h>

#include "Game.h"

int main(int, char**) {

  if (!(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) {
    std::printf("IMG_Init failed: %s\n", IMG_GetError());
    // handle error
  }

  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    std::printf("SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }

  if (TTF_Init() != 0) {
    std::printf("TTF_Init failed: %s\n", TTF_GetError());
    SDL_Quit();
    return 1;
  }

  SDL_Window* window = SDL_CreateWindow(
    "SDL2 Starter",
    SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
    960, 540,
    SDL_WINDOW_SHOWN
  );

  if (!window) {
    std::printf("SDL_CreateWindow failed: %s\n", SDL_GetError());
    TTF_Quit();
    SDL_Quit();
    return 1;
  }

  SDL_Renderer* renderer = SDL_CreateRenderer(
    window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
  );

  if (!renderer) {
    std::printf("SDL_CreateRenderer failed: %s\n", SDL_GetError());
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    return 1;
  }

  // Load font (run from project root so assets/... resolves)
  TTF_Font* font = TTF_OpenFont("assets/fonts/DejaVuSans.ttf", 28);
  if (!font) {
    std::printf("TTF_OpenFont failed: %s\n", TTF_GetError());
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    return 1;
  }

  {
    // IMPORTANT:
    // Game may destroy + recreate the renderer when toggling fullscreen / resizing.
    // Therefore, renderer lifetime is managed by Game after construction.
    Game game(window, renderer, font);
    game.run();
  }

  TTF_CloseFont(font);

  // IMPORTANT: Do NOT destroy renderer here.
  // Game owns it after you pass it in (because it can recreate it internally).
  SDL_DestroyWindow(window);

  TTF_Quit();
  SDL_Quit();
  IMG_Quit();
  
  return 0;
}
