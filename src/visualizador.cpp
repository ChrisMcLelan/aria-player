/* Visualizador Milkdrop para Linux.
 *
 * Usa projectM, el motor libre que dibuja las preajustes .milk de Milkdrop.
 * La ventana es de SDL2 porque GTK3 solo ofrece OpenGL 3.2 core y projectM
 * necesita un contexto compatible (2.1).
 * Toma el audio del monitor de PulseAudio, así que sigue lo que suene.
 *
 * Teclas: N o flecha derecha = siguiente preajuste
 *         P o flecha izquierda = anterior
 *         F = pantalla completa
 *         Esc = salir de pantalla completa
 *         Q = cerrar
 */
#include <SDL2/SDL.h>
#include <projectM.hpp>
#include <pulse/simple.h>
#include <pulse/error.h>
#include <GL/gl.h>

#include <sys/stat.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static projectM *pm = nullptr;
static SDL_Window *ventana = nullptr;
static SDL_GLContext contexto = nullptr;
static pa_simple *pulse = nullptr;
static std::atomic<bool> vivo{true};
static std::mutex candado;
static std::vector<float> pendiente;
static int ancho = 960;
static int alto = 600;
static std::string carpeta_presets;
static const char *fuente_audio = nullptr;

static std::string monitor_por_defecto(void)
{
  std::string salida;
  FILE *f = popen("pactl get-default-sink 2>/dev/null", "r");
  if (f) {
    char linea[256] = {0};
    if (fgets(linea, sizeof(linea), f)) {
      salida = linea;
      while (!salida.empty() && (salida.back() == '\n' || salida.back() == '\r'))
        salida.pop_back();
    }
    pclose(f);
  }
  if (salida.empty())
    salida = "@DEFAULT_SINK@";
  return salida + ".monitor";
}

static void hilo_audio(void)
{
  pa_sample_spec formato;
  formato.format = PA_SAMPLE_FLOAT32LE;
  formato.channels = 2;
  formato.rate = 44100;

  int error = 0;
  pulse = pa_simple_new(nullptr, "visualizador_milkdrop", PA_STREAM_RECORD,
                        fuente_audio, "audio", &formato, nullptr, nullptr, &error);
  if (!pulse) {
    std::fprintf(stderr, "No pude escuchar el audio: %s\n", pa_strerror(error));
    return;
  }

  std::vector<float> bloque(2048 * 2);
  while (vivo) {
    if (pa_simple_read(pulse, bloque.data(), bloque.size() * sizeof(float), &error) < 0) {
      std::fprintf(stderr, "Error leyendo audio: %s\n", pa_strerror(error));
      break;
    }
    std::lock_guard<std::mutex> guarda(candado);
    pendiente.insert(pendiente.end(), bloque.begin(), bloque.end());
    if (pendiente.size() > 44100 * 2 * 2) /* como mucho 2 segundos */
      pendiente.erase(pendiente.begin(), pendiente.end() - 44100 * 2);
  }
  pa_simple_free(pulse);
  pulse = nullptr;
}

static void crear_motor(int w, int h)
{
  projectM::Settings ajustes;
  ajustes.meshX = 48;
  ajustes.meshY = 36;
  ajustes.fps = 60;
  ajustes.textureSize = 1024;
  ajustes.windowWidth = w;
  ajustes.windowHeight = h;
  ajustes.presetURL = carpeta_presets;
  ajustes.titleFontURL = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
  ajustes.menuFontURL = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf";
  ajustes.smoothPresetDuration = 5;
  ajustes.presetDuration = 30;
  ajustes.beatSensitivity = 1.0f;
  ajustes.aspectCorrection = true;
  ajustes.easterEgg = 1.0f;
  ajustes.shuffleEnabled = true;
  ajustes.softCutRatingsEnabled = false;

  pm = new projectM(ajustes);
  pm->projectM_resetGL(w, h);
  if (pm->getPlaylistSize() > 0)
    pm->selectNext(true); /* empieza con una preajuste de verdad, no la de espera */
}

static bool es_carpeta(const std::string &ruta)
{
  struct stat datos;
  return stat(ruta.c_str(), &datos) == 0 && S_ISDIR(datos.st_mode);
}

static std::string buscar_presets(const char *ruta_binario)
{
  if (!carpeta_presets.empty() && es_carpeta(carpeta_presets))
    return carpeta_presets;

  std::string exe(ruta_binario);
  size_t barra = exe.find_last_of('/');
  std::string dir = barra == std::string::npos ? "." : exe.substr(0, barra);
  std::string propio = dir + "/../extraido/Plugins/Milkdrop2/presets";
  if (es_carpeta(propio))
    return propio;
  return "/usr/share/projectM/presets";
}

int main(int argc, char **argv)
{
  for (int i = 1; i < argc; i++) {
    if (std::strcmp(argv[i], "--presets") == 0 && i + 1 < argc)
      carpeta_presets = argv[++i];
    else if (std::strcmp(argv[i], "--fuente") == 0 && i + 1 < argc)
      fuente_audio = argv[++i];
  }

  /* Si el reproductor usa una salida concreta, se escucha esa. */
  std::string monitor;
  const char *salida = std::getenv("PULSE_SINK");
  if (salida && *salida)
    monitor = std::string(salida) + ".monitor";
  else
    monitor = monitor_por_defecto();
  if (!fuente_audio)
    fuente_audio = monitor.c_str();

  carpeta_presets = buscar_presets(argv[0]);

  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    std::fprintf(stderr, "No pude iniciar SDL: %s\n", SDL_GetError());
    return 1;
  }

  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);

  ventana = SDL_CreateWindow("Milkdrop", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             ancho, alto, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                 SDL_WINDOW_SHOWN);
  if (!ventana) {
    std::fprintf(stderr, "No pude crear la ventana: %s\n", SDL_GetError());
    return 1;
  }

  contexto = SDL_GL_CreateContext(ventana);
  if (!contexto) {
    std::fprintf(stderr, "No pude crear el contexto OpenGL: %s\n", SDL_GetError());
    return 1;
  }
  SDL_GL_MakeCurrent(ventana, contexto);
  SDL_GL_SetSwapInterval(0);

  crear_motor(ancho, alto);

  char titulo[256];
  std::snprintf(titulo, sizeof(titulo), "Milkdrop (projectM) - %u preajustes",
                pm->getPlaylistSize());
  SDL_SetWindowTitle(ventana, titulo);

  std::thread(hilo_audio).detach();

  bool lleno = false;
  Uint32 ultimo = SDL_GetTicks();
  bool depurar = std::getenv("VIZ_DEBUG") != nullptr;
  double suma = 0.0;
  int cuenta = 0;

  while (vivo) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) {
        vivo = false;
      } else if (ev.type == SDL_KEYDOWN) {
        switch (ev.key.keysym.sym) {
          case SDLK_n:
          case SDLK_RIGHT:
            pm->selectNext(true);
            break;
          case SDLK_p:
          case SDLK_LEFT:
            pm->selectPrevious(true);
            break;
          case SDLK_f:
            lleno = !lleno;
            SDL_SetWindowFullscreen(ventana, lleno ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            break;
          case SDLK_ESCAPE:
            if (lleno) {
              lleno = false;
              SDL_SetWindowFullscreen(ventana, 0);
            }
            break;
          case SDLK_q:
            vivo = false;
            break;
          default:
            break;
        }
      } else if (ev.type == SDL_WINDOWEVENT &&
                 ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
        ancho = ev.window.data1;
        alto = ev.window.data2;
        if (ancho > 1 && alto > 1) {
          SDL_GL_MakeCurrent(ventana, contexto);
          pm->projectM_resetGL(ancho, alto);
        }
      }
    }

    std::vector<float> bloque;
    {
      std::lock_guard<std::mutex> guarda(candado);
      bloque.swap(pendiente);
    }
    if (!bloque.empty()) {
      pm->pcm()->addPCMfloat(bloque.data(), (int)bloque.size());
      if (depurar) {
        for (float v : bloque)
          suma += (double)v * v;
        cuenta += (int)bloque.size();
      }
    }
    if (depurar && cuenta >= 44100 * 2) {
      std::printf("audio RMS %.4f\n", std::sqrt(suma / cuenta));
      std::fflush(stdout);
      suma = 0.0;
      cuenta = 0;
    }

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    pm->renderFrame();
    SDL_GL_SwapWindow(ventana);

    /* Limita a unos 60 cuadros por segundo. */
    Uint32 ahora = SDL_GetTicks();
    Uint32 gastado = ahora - ultimo;
    if (gastado < 16)
      SDL_Delay(16 - gastado);
    ultimo = SDL_GetTicks();
  }

  vivo = false;
  delete pm;
  pm = nullptr;
  SDL_GL_DeleteContext(contexto);
  SDL_DestroyWindow(ventana);
  SDL_Quit();
  return 0;
}
