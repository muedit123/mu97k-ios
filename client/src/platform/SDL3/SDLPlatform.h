#pragma once
#include "platform/IInput.h"
#include <SDL3/SDL.h>
namespace Platform {
using InputSink = void (*)(const InputEvent&);
using CloseSink = void (*)();
// Devuelve true si el HUD móvil consumió el toque (nx, ny en [0..1]).
// phase: 0=down, 1=motion, 2=up/cancel.
using TouchFilter = bool (*)(int phase, uint64_t fingerId, float nx, float ny);
// El host decide cómo despachar al juego; el backend no depende de sus globales.
void BindSDLCallbacks(InputSink input, CloseSink close);
void BindSDLTouchFilter(TouchFilter filter);
void DeliverSDLInput(const InputEvent& event);
SDL_Window* SDLWindow();
void InstallSDLInput();
void RemoveSDLInput();
// Bombeo de input; IWindow::ServiceEvents también sondea el transporte.
void ServiceSDLEvents(bool pumpNative);
void SetSDLSuspended(bool suspended);
bool IsSDLSuspended();
}
