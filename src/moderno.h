/* Motor mínimo de skins modernas de Aria Player (.wal / Wasabi XML).
 * Lee el XML, los bitmaps y los grupos; dibuja el reproductor y dice qué
 * botón o deslizador se pulsó. No ejecuta scripts MAKI.
 */
#ifndef MODERNO_H
#define MODERNO_H

#include <gtk/gtk.h>

typedef struct _Moderno Moderno;

typedef struct {
  const char *titulo;
  const char *tiempo;
  double fraccion; /* 0..1 de la canción */
  double volumen;  /* 0..1 */
  int estado;      /* 0 parado, 1 reproduciendo, 2 pausa */
} ModernoEstado;

typedef struct {
  const char *accion; /* "PLAY", "PAUSE", "STOP", "SEEK", "VOLUME"... */
  gboolean slider;
  double fraccion;
} ToqueModerno;

Moderno *moderno_cargar(const char *ruta, gchar **error);
void moderno_liberar(Moderno *m);
int moderno_ancho(Moderno *m);
int moderno_alto(Moderno *m);
const char *moderno_nombre(Moderno *m);
void moderno_dibujar(Moderno *m, cairo_t *cr, const ModernoEstado *e);
gboolean moderno_toque(Moderno *m, double x, double y, ToqueModerno *t);
double moderno_fraccion(Moderno *m, const char *accion, double x);

#endif
