/* aria_player_latest_full_exe — reproductor de música nativo de Linux.
 * Plantilla de ARIA: GTK3 para la ventana y el GStreamer del sistema para el sonido.
 * Carga skins clásicas de Aria Player 2.x (.wsz): ventana, botones, barra de posición,
 * volumen y colores de la lista desde los BMP de la skin.
 * El GStreamer se carga con dlopen, así que no hacen falta sus cabeceras de desarrollo.
 */
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

#define _GNU_SOURCE
#include <dlfcn.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "moderno.h"

/* ---------------- Envoltorio mínimo de GStreamer ---------------- */
typedef struct _GstElement GstElement;

typedef enum {
  GST_STATE_NULL = 1,
  GST_STATE_READY = 2,
  GST_STATE_PAUSED = 3,
  GST_STATE_PLAYING = 4
} GstState;

typedef enum {
  GST_FORMAT_DEFAULT = 1,
  GST_FORMAT_BYTES = 2,
  GST_FORMAT_TIME = 3
} GstFormat;

enum {
  GST_SEEK_FLAG_FLUSH = 1,
  GST_SEEK_FLAG_ACCURATE = 2
};

#define GST_SECOND ((gint64)1000000000)

static void *lib_gst = NULL;
static void (*fn_gst_init)(int *, char ***);
static GstElement *(*fn_parse_launch)(const char *, GError **);
static gint (*fn_set_state)(GstElement *, GstState);
static gboolean (*fn_query_position)(GstElement *, GstFormat, gint64 *);
static gboolean (*fn_query_duration)(GstElement *, GstFormat, gint64 *);
static gboolean (*fn_seek_simple)(GstElement *, GstFormat, gint, gint64);
static GstElement *(*fn_bin_get_by_name)(GstElement *, const char *);
static GstElement *(*fn_parse_bin)(const gchar *, gboolean, GError **);
static void *(*fn_get_bus)(GstElement *);
static void *(*fn_bus_timed_pop_filtered)(void *, gint64, guint);
static void (*fn_message_parse_error)(void *, GError **, gchar **);
static void (*fn_message_parse_tag)(void *, void **);
static gboolean (*fn_tag_list_get_string)(void *, const gchar *, gchar **);
static void (*fn_message_unref)(void *);
static void (*fn_object_unref)(void *);
static const gchar *(*fn_message_type_name)(void *);
static void *(*fn_message_get_structure)(void *);
static const gchar *(*fn_structure_get_name)(const void *);
static const void *(*fn_structure_get_value)(const void *, const gchar *);
static GType (*fn_structure_get_field_type)(const void *, const gchar *);
static guint (*fn_value_list_get_size)(const void *);
static const void *(*fn_value_list_get_value)(const void *, guint);

static gboolean cargar_gstreamer(void)
{
  lib_gst = dlopen("libgstreamer-1.0.so.0", RTLD_LAZY | RTLD_GLOBAL);
  if (!lib_gst)
    lib_gst = dlopen("libgstreamer-1.0.so", RTLD_LAZY | RTLD_GLOBAL);
  if (!lib_gst)
    return FALSE;

  fn_gst_init = dlsym(lib_gst, "gst_init");
  fn_parse_launch = dlsym(lib_gst, "gst_parse_launch");
  fn_set_state = dlsym(lib_gst, "gst_element_set_state");
  fn_query_position = dlsym(lib_gst, "gst_element_query_position");
  fn_query_duration = dlsym(lib_gst, "gst_element_query_duration");
  fn_seek_simple = dlsym(lib_gst, "gst_element_seek_simple");
  fn_bin_get_by_name = dlsym(lib_gst, "gst_bin_get_by_name");
  fn_parse_bin = dlsym(lib_gst, "gst_parse_bin_from_description");
  fn_get_bus = dlsym(lib_gst, "gst_element_get_bus");
  fn_bus_timed_pop_filtered = dlsym(lib_gst, "gst_bus_timed_pop_filtered");
  fn_message_parse_error = dlsym(lib_gst, "gst_message_parse_error");
  fn_message_parse_tag = dlsym(lib_gst, "gst_message_parse_tag");
  fn_tag_list_get_string = dlsym(lib_gst, "gst_tag_list_get_string");
  fn_message_unref = dlsym(lib_gst, "gst_message_unref");
  fn_object_unref = dlsym(lib_gst, "gst_object_unref");
  fn_message_type_name = dlsym(lib_gst, "gst_message_type_name");
  fn_message_get_structure = dlsym(lib_gst, "gst_message_get_structure");
  fn_structure_get_name = dlsym(lib_gst, "gst_structure_get_name");
  fn_structure_get_value = dlsym(lib_gst, "gst_structure_get_value");
  fn_structure_get_field_type = dlsym(lib_gst, "gst_structure_get_field_type");
  fn_value_list_get_size = dlsym(lib_gst, "gst_value_list_get_size");
  fn_value_list_get_value = dlsym(lib_gst, "gst_value_list_get_value");

  return fn_gst_init && fn_parse_launch && fn_set_state &&
         fn_query_position && fn_query_duration && fn_seek_simple &&
         fn_bin_get_by_name && fn_parse_bin && fn_get_bus &&
         fn_bus_timed_pop_filtered && fn_message_parse_error &&
         fn_message_unref;
}

/* ---------------- Colores y medidas de la skin clásica ---------------- */
#define SKIN_ANCHO 275
#define SKIN_ALTO 116
#define SKIN_ALTO_THUMB_POS 10
#define SKIN_ANCHO_THUMB_POS 29
#define SKIN_ANCHO_THUMB_VOL 28

typedef struct {
  int x, y, w, h;
} Zona;

static const Zona Z_PREV = {16, 88, 23, 18};
static const Zona Z_PLAY = {39, 88, 23, 18};
static const Zona Z_PAUSE = {62, 88, 23, 18};
static const Zona Z_STOP = {85, 88, 23, 18};
static const Zona Z_NEXT = {108, 88, 23, 18};
static const Zona Z_POS = {16, 72, 248, 10};
static const Zona Z_VOL = {107, 57, 68, 13};

/* Ecualizador: la ventana mide 275x116 y los mandos salen de eqmain.bmp */
#define EQ_ANCHO 275
#define EQ_ALTO 116
#define EQ_MANDO_ANCHO 16
#define EQ_MANDO_ALTO 20
#define EQ_Y_ARRIBA 38.0
#define EQ_Y_ABAJO 100.0
#define EQ_BANDA_ALTO 63
#define EQ_BANDA_ANCHO 14

/* Posiciones tomadas del CSS de Webamp (equalizer-window.css) */
static int eq_banda_x(int i)
{
  if (i == 0)
    return 21; /* preamplificador */
  return 78 + 18 * (i - 1);
}

typedef struct {
  gboolean activa;
  gchar *carpeta; /* carpeta temporal que se borra al salir */
  gchar *raiz;    /* carpeta de la skin dentro del ZIP: puede estar anidada */
  gchar *nombre;
  GdkPixbuf *main;
  GdkPixbuf *cbuttons;
  GdkPixbuf *titlebar;
  GdkPixbuf *numbers;
  GdkPixbuf *posbar;
  GdkPixbuf *volume;
  GdkPixbuf *shufrep;
  GdkPixbuf *playpix;
  GdkPixbuf *text;
  GdkPixbuf *pledit;
  GdkPixbuf *playpaus;
  GdkPixbuf *eqmain;
  gint factor; /* 1 = BMP de 275 px; 2 = BMP al doble (nítidos en pantalla 2x) */
  GdkRGBA color_texto;
  GdkRGBA color_fondo;
  GdkRGBA color_selec;
  GdkRGBA color_actual;
  gchar *fuente;
} Skin;

static Skin skin;
static GtkWidget *area_skin = NULL;
static GtkWidget *area_playlist = NULL;
static GtkWidget *caja_modulos = NULL;
static GtkWidget *modulo_wrapper[3] = {NULL, NULL, NULL};
static int modulo_menu_activo = 0;
static GtkWidget *caja_gtk = NULL;
static GtkWidget *caja_principal = NULL;
static gdouble ui_escala = 1.0; /* tamaño de la ventana con skin: 1x o 2x */
static gint pl_desplazamiento = 0;
static GtkWidget *caja_normal = NULL;
static GtkWidget *boton_skin = NULL;
static GtkCssProvider *prov_skin = NULL;
static gint skin_boton = -1;
static gboolean skin_arrastre_pos = FALSE;
static gboolean skin_arrastre_vol = FALSE;

/* Ventana del ecualizador con la skin */
static GtkWidget *area_eq = NULL;
static gdouble eq_bandas[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static gdouble eq_preamp_db = 0.0;
static gint eq_arrastre = -1; /* 0 = preamp, 1..10 = bandas */
static gdouble balance_audio = 0.0; /* -1 izquierda, 1 derecha */
static GstElement *preamplificador = NULL;
static GstElement *panorama = NULL;

/* ---------------- Estado de la aplicación ---------------- */
enum {
  COL_TITULO,
  COL_URI,
  COL_BUSQUEDA,
  COL_DURACION,
  COL_ARTISTA,
  N_COLUMNAS
};

static GtkWidget *ventana = NULL;
static GtkWidget *vista = NULL;
static GtkWidget *entrada_buscar = NULL;
static GtkWidget *etiqueta_pista = NULL;
static GtkWidget *etiqueta_tiempo = NULL;
static GtkWidget *escala_pos = NULL;
static GtkWidget *escala_vol = NULL;
static GtkWidget *boton_play = NULL;

static GtkListStore *modelo = NULL;
static GtkTreeModelFilter *filtro = NULL;

static GstElement *playbin = NULL;
static void *bus_gst = NULL;
static char *ultimo_error_uri = NULL;
static char *uri_actual = NULL;
static char *titulo_actual = NULL;
static gint64 duracion_ns = 0;
static gint64 posicion_ns = 0;
static gboolean reproduciendo = FALSE;
static gboolean cambiando_escala = FALSE;
static gint64 seek_pendiente_ns = -1; /* salto que se aplica cuando ya hay duración */

static gboolean modo_autotest = FALSE;
static gint autotest_ms = 0;
static gint codigo_salida = 0;

/* Cadena de audio: remuestreo + ecualizador + compresor para no saturar */
static GstElement *filtro_audio = NULL;
static GstElement *ecualizador = NULL;
static GstElement *atenuador = NULL;
static GstElement *volumen_audio = NULL;
static void aplicar_volumen(gdouble v);
static void aplicar_eq(void);
static void aplicar_pan(gdouble v);
static void agregar_ruta(const char *ruta);
static gchar *sondeo_duracion(const char *uri);
static gboolean lista_vacia(void);
static void historial_anadir(const char *uri, const char *titulo);
static gboolean audio_mejorado = TRUE;
static gboolean normalizar_rg = FALSE;
static gdouble eq_graves = 0.0, eq_medios = 0.0, eq_agudos = 0.0;

/* Modos de reproducción y utilidades nativas (lo que hacían los plugins) */
static gboolean repetir = FALSE;
static gboolean aleatorio = FALSE;
static gboolean silenciado = FALSE;
static gdouble volumen_guardado = 0.8;
static GtkWidget *b_repetir = NULL;
static GtkWidget *b_aleatorio = NULL;

/* Funciones nuevas: analizador, carátula, karaoke, vídeo y atajos globales */
static GstElement *espectro = NULL;
static gdouble niveles_espectro[64];
static gint n_niveles_espectro = 0;
static gboolean ventana_plegada = FALSE;
static gboolean tamano_doble = FALSE;
static gboolean eq_estaba_visible = FALSE;
static gboolean fundido_activo = TRUE;
static gboolean avisos_activos = TRUE;
static gdouble factor_fundido = 1.0;
static GQueue *cola_siguiente = NULL;
static GtkWidget *ventana_caratula = NULL;
static GtkWidget *imagen_caratula = NULL;
static GtkWidget *ventana_karaoke = NULL;
static GtkWidget *etiqueta_karaoke = NULL;
static GtkWidget *ventana_video = NULL;
static GstElement *sumidero_video = NULL;
static GPtrArray *letra_lineas = NULL;  /* LineaLetra* */
static gchar *artista_actual = NULL;

static void cb_milkdrop(GtkWidget *w, gpointer datos);
static void cb_play_pausa(GtkWidget *w, gpointer datos);
static void cb_siguiente(GtkWidget *w, gpointer datos);
static void cb_anterior(GtkWidget *w, gpointer datos);
static void cb_mostrar_eq(GtkWidget *w, gpointer datos);
static void mostrar_karaoke(GtkWidget *w, gpointer datos);
static void mostrar_caratula(GtkWidget *w, gpointer datos);
static void alternar_plegado(void);
static void alternar_doble(void);
static void actualizar_karaoke(void);
static void cb_encolar(GtkWidget *w, gpointer datos);
static void cb_ordenar_artista(GtkWidget *w, gpointer datos);
static void cb_ordenar_duracion(GtkWidget *w, gpointer datos);
static void cb_karaoke_youtube(GtkWidget *w, gpointer datos);
static void cb_karaoke_ia_youtube(GtkWidget *w, gpointer datos);
static void cb_media_library(GtkWidget *w, gpointer datos);
static void cb_visualizaciones(GtkWidget *w, gpointer datos);
static void cb_reproducir_cd(GtkWidget *w, gpointer datos);
static void cb_entrada_linea(GtkWidget *w, gpointer datos);
static void cb_transmision(GtkWidget *w, gpointer datos);
static void srv_detener(void);
static void agregar_url(const char *url, const char *titulo, gboolean empezar);
static void aviso(const char *texto);
static gchar *ml_listas_dir(void);
static void cargar_lista_archivo(const char *ruta);

/* ---------------- Utilidades ---------------- */
static gboolean es_audio(const char *ruta)
{
  static const char *exts[] = {
    ".mp3", ".flac", ".wav", ".ogg", ".oga", ".opus", ".m4a", ".m4b",
    ".aac", ".wma", ".aiff", ".aif", ".ape", ".mpc", ".wv", ".mid",
    ".mod", ".s3m", ".xm",
    /* vídeo */
    ".mp4", ".m4v", ".mkv", ".avi", ".webm", ".mov", ".flv", ".wmv",
    ".mpg", ".mpeg", ".ts", ".m2ts", ".3gp", ".ogv", NULL
  };
  char *minus = g_ascii_strdown(ruta, -1);
  size_t largo = strlen(minus);
  gboolean vale = FALSE;

  for (int i = 0; exts[i]; i++) {
    size_t n = strlen(exts[i]);
    if (largo > n && strcmp(minus + largo - n, exts[i]) == 0) {
      vale = TRUE;
      break;
    }
  }
  g_free(minus);
  return vale;
}

static gboolean es_video_archivo(const char *ruta)
{
  static const char *exts[] = {
    ".mp4", ".m4v", ".mkv", ".avi", ".webm", ".mov", ".flv", ".wmv",
    ".mpg", ".mpeg", ".ts", ".m2ts", ".3gp", ".ogv", NULL
  };
  char *minus = g_ascii_strdown(ruta, -1);
  size_t largo = strlen(minus);
  gboolean vale = FALSE;
  for (int i = 0; exts[i]; i++) {
    size_t n = strlen(exts[i]);
    if (largo > n && strcmp(minus + largo - n, exts[i]) == 0) {
      vale = TRUE;
      break;
    }
  }
  g_free(minus);
  return vale;
}

/* ---------------- Lectura de etiquetas (ID3, FLAC, OGG) ---------------- */
typedef struct {
  gchar *titulo;
  gchar *artista;
  gchar *album;
  gchar *genero;
  GByteArray *caratula;
} Etiquetas;

static void etiquetas_liberar(Etiquetas *e)
{
  if (!e)
    return;
  g_free(e->titulo);
  g_free(e->artista);
  g_free(e->album);
  g_free(e->genero);
  if (e->caratula)
    g_byte_array_free(e->caratula, TRUE);
  g_free(e);
}

/* Texto de un marco ID3: el primer byte dice la codificación */
static gchar *id3_texto(const guint8 *d, gsize n)
{
  if (n < 2)
    return NULL;
  guint8 enc = d[0];
  const guint8 *p = d + 1;
  gsize m = n - 1;
  while (m > 0 && p[m - 1] == 0)
    m--;
  if (m == 0)
    return NULL;

  gchar *s = NULL;
  if (enc == 1 || enc == 2) {
    gboolean be = (enc == 2);
    gsize inicio = 0;
    if (enc == 1 && m >= 2) {
      if (p[0] == 0xFF && p[1] == 0xFE)
        inicio = 2;
      else if (p[0] == 0xFE && p[1] == 0xFF) {
        inicio = 2;
        be = TRUE;
      }
    }
    gsize caracteres = (m - inicio) / 2;
    gunichar2 *tmp = g_new(gunichar2, caracteres + 1);
    for (gsize i = 0; i < caracteres; i++) {
      guint8 a = p[inicio + i * 2];
      guint8 b = p[inicio + i * 2 + 1];
      tmp[i] = be ? (gunichar2)((a << 8) | b) : (gunichar2)((b << 8) | a);
    }
    s = g_utf16_to_utf8(tmp, caracteres, NULL, NULL, NULL);
    g_free(tmp);
  } else if (enc == 3) {
    s = g_strndup((const char *)p, m);
  } else {
    s = g_convert((const char *)p, m, "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
  }
  if (s) {
    g_strstrip(s);
    if (!*s) {
      g_free(s);
      s = NULL;
    }
  }
  return s;
}

static void id3_apic(const guint8 *d, gsize n, Etiquetas *e)
{
  if (e->caratula || n < 5)
    return;
  guint8 enc = d[0];
  gsize i = 1;
  while (i < n && d[i])
    i++;
  i++;
  if (i >= n)
    return;
  i++;
  if (enc == 1 || enc == 2) {
    while (i + 1 < n && !(d[i] == 0 && d[i + 1] == 0))
      i += 2;
    i += 2;
  } else {
    while (i < n && d[i])
      i++;
    i++;
  }
  if (i >= n)
    return;
  e->caratula = g_byte_array_new();
  g_byte_array_append(e->caratula, d + i, (guint)(n - i));
}

static gsize id3_tamano_syncsafe(const guint8 *d)
{
  return ((gsize)(d[0] & 0x7f) << 21) | ((gsize)(d[1] & 0x7f) << 14) |
         ((gsize)(d[2] & 0x7f) << 7) | (gsize)(d[3] & 0x7f);
}

static void etiquetas_id3v2(FILE *f, Etiquetas *e)
{
  guint8 h[10];
  fseek(f, 0, SEEK_SET);
  if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3) != 0)
    return;
  int ver = h[3];
  guint8 flags = h[5];
  gsize tam = id3_tamano_syncsafe(h + 6);
  if (tam == 0 || tam > 64u * 1024u * 1024u)
    return;
  guint8 *d = g_malloc(tam);
  gsize leido = fread(d, 1, tam, f);
  gsize pos = 0;
  if ((flags & 0x40) && leido >= 4) {
    if (ver >= 4)
      pos = id3_tamano_syncsafe(d);
    else
      pos = ((gsize)d[0] << 24) | ((gsize)d[1] << 16) | ((gsize)d[2] << 8) | d[3];
    pos += 4;
  }
  if (ver == 2) {
    /* ID3v2.2: cabecera de 6 bytes y nombres de 3 letras */
    while (pos + 6 <= leido) {
      if (!d[pos])
        break;
      char id[4] = {(char)d[pos], (char)d[pos + 1], (char)d[pos + 2], 0};
      gsize fs = ((gsize)d[pos + 3] << 16) | ((gsize)d[pos + 4] << 8) | d[pos + 5];
      pos += 6;
      if (fs == 0 || fs > leido - pos)
        break;
      if (!strcmp(id, "TT2") && !e->titulo)
        e->titulo = id3_texto(d + pos, fs);
      else if (!strcmp(id, "TP1") && !e->artista)
        e->artista = id3_texto(d + pos, fs);
      else if (!strcmp(id, "TAL") && !e->album)
        e->album = id3_texto(d + pos, fs);
      pos += fs;
    }
  } else {
    while (pos + 10 <= leido) {
      if (!d[pos] && !d[pos + 1] && !d[pos + 2] && !d[pos + 3])
        break;
      char id[5] = {(char)d[pos], (char)d[pos + 1], (char)d[pos + 2],
                    (char)d[pos + 3], 0};
      gsize fs;
      if (ver >= 4)
        fs = id3_tamano_syncsafe(d + pos + 4);
      else
        fs = ((gsize)d[pos + 4] << 24) | ((gsize)d[pos + 5] << 16) |
             ((gsize)d[pos + 6] << 8) | d[pos + 7];
      pos += 10;
      if (fs == 0 || fs > leido - pos)
        break;
      if (!strcmp(id, "TIT2") && !e->titulo)
        e->titulo = id3_texto(d + pos, fs);
      else if (!strcmp(id, "TPE1") && !e->artista)
        e->artista = id3_texto(d + pos, fs);
      else if (!strcmp(id, "TALB") && !e->album)
        e->album = id3_texto(d + pos, fs);
      else if (!strcmp(id, "TCON") && !e->genero)
        e->genero = id3_texto(d + pos, fs);
      else if (!strcmp(id, "APIC"))
        id3_apic(d + pos, fs, e);
      pos += fs;
    }
  }
  g_free(d);
}

static void etiquetas_id3v1(FILE *f, Etiquetas *e)
{
  guint8 d[128];
  if (fseek(f, -128, SEEK_END) != 0)
    return;
  if (fread(d, 1, 128, f) != 128 || memcmp(d, "TAG", 3) != 0)
    return;
  if (!e->titulo && d[3])
    e->titulo = g_convert((const char *)d + 3, strnlen((const char *)d + 3, 30),
                          "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
  if (!e->artista && d[33])
    e->artista = g_convert((const char *)d + 33, strnlen((const char *)d + 33, 30),
                           "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
  if (!e->album && d[63])
    e->album = g_convert((const char *)d + 63, strnlen((const char *)d + 63, 30),
                         "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
}

/* Comentarios Vorbis: bloques de longitud + "CLAVE=valor" */
static void comentarios_vorbis(const guint8 *d, gsize n, Etiquetas *e)
{
  gsize i = 0;
  while (i + 4 <= n) {
    guint32 largo = (guint32)d[i] | ((guint32)d[i + 1] << 8) |
                    ((guint32)d[i + 2] << 16) | ((guint32)d[i + 3] << 24);
    i += 4;
    if (largo == 0 || largo > n - i)
      break;
    const char *c = (const char *)(d + i);
    gsize k = 0;
    while (k < largo && c[k] != '=')
      k++;
    if (k < largo) {
      gchar *clave = g_ascii_strdown(g_strndup(c, k), -1);
      gchar *valor = g_strndup(c + k + 1, largo - k - 1);
      if (!strcmp(clave, "title") && !e->titulo)
        e->titulo = valor;
      else if (!strcmp(clave, "artist") && !e->artista)
        e->artista = valor;
      else if (!strcmp(clave, "album") && !e->album)
        e->album = valor;
      else if (!strcmp(clave, "genre") && !e->genero)
        e->genero = valor;
      else
        g_free(valor);
      g_free(clave);
    }
    i += largo;
  }
}

static void etiquetas_flac(FILE *f, Etiquetas *e)
{
  guint8 cab[4];
  fseek(f, 0, SEEK_SET);
  if (fread(cab, 1, 4, f) != 4 || memcmp(cab, "fLaC", 4) != 0)
    return;
  for (;;) {
    guint8 h[4];
    if (fread(h, 1, 4, f) != 4)
      break;
    gboolean ultimo = (h[0] & 0x80) != 0;
    int tipo = h[0] & 0x7f;
    gsize largo = ((gsize)h[1] << 16) | ((gsize)h[2] << 8) | h[3];
    if (tipo == 4 && largo < 4u * 1024u * 1024u) {
      guint8 *d = g_malloc(largo);
      if (fread(d, 1, largo, f) == largo && largo >= 8) {
        guint32 vl = (guint32)d[0] | ((guint32)d[1] << 8) |
                     ((guint32)d[2] << 16) | ((guint32)d[3] << 24);
        gsize off = 4 + vl;
        if (off + 4 <= largo)
          comentarios_vorbis(d + off, largo - off, e);
      }
      g_free(d);
    } else if (largo > 0) {
      fseek(f, (long)largo, SEEK_CUR);
    }
    if (ultimo)
      break;
  }
}

/* OGG y Opus: buscar los campos en el texto del comentario */
static void etiquetas_ogg(FILE *f, Etiquetas *e)
{
  static const char *claves[] = {"TITLE=", "ARTIST=", "ALBUM=", "GENRE=", NULL};
  gsize n = 256u * 1024u;
  guint8 *d = g_malloc(n);
  fseek(f, 0, SEEK_SET);
  gsize leido = fread(d, 1, n, f);
  gchar **campos[] = {&e->titulo, &e->artista, &e->album, &e->genero};
  for (int i = 0; claves[i]; i++) {
    if (*campos[i])
      continue;
    const guint8 *p = NULL;
    if (leido > strlen(claves[i])) {
      for (gsize k = 0; k + strlen(claves[i]) <= leido; k++) {
        if (memcmp(d + k, claves[i], strlen(claves[i])) == 0) {
          p = d + k + strlen(claves[i]);
          break;
        }
      }
    }
    if (!p)
      continue;
    gsize max = leido - (gsize)(p - d);
    gsize m = 0;
    while (m < max && m < 500 && p[m] && p[m] != '\n' && p[m] != '\r')
      m++;
    if (m > 0)
      *campos[i] = g_convert((const char *)p, m, "UTF-8", "UTF-8", NULL, NULL, NULL);
  }
  g_free(d);
}

static Etiquetas *leer_etiquetas(const char *ruta)
{
  FILE *f = fopen(ruta, "rb");
  if (!f)
    return NULL;
  Etiquetas *e = g_new0(Etiquetas, 1);
  etiquetas_id3v2(f, e);
  if (!e->titulo || !e->artista)
    etiquetas_id3v1(f, e);
  etiquetas_flac(f, e);
  if (!e->titulo || !e->artista || !e->album)
    etiquetas_ogg(f, e);
  fclose(f);
  return e;
}

static gchar *formatear_tiempo(gint64 ns)
{
  if (ns < 0)
    ns = 0;
  gint64 seg = ns / GST_SECOND;
  return g_strdup_printf("%" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT,
                         seg / 60, seg % 60);
}

static gboolean iter_de_uri(GtkTreeModel *m, const char *uri, GtkTreeIter *salida)
{
  GtkTreeIter it;
  gboolean ok = gtk_tree_model_get_iter_first(m, &it);

  while (ok) {
    gchar *u = NULL;
    gtk_tree_model_get(m, &it, COL_URI, &u, -1);
    gboolean igual = (g_strcmp0(u, uri) == 0);
    g_free(u);
    if (igual) {
      *salida = it;
      return TRUE;
    }
    ok = gtk_tree_model_iter_next(m, &it);
  }
  return FALSE;
}

static gboolean es_visible(GtkTreeModel *m, GtkTreeIter *it, gpointer datos)
{
  (void)datos;
  const char *texto = entrada_buscar ? gtk_entry_get_text(GTK_ENTRY(entrada_buscar)) : "";
  if (!texto || !*texto)
    return TRUE;

  gchar *busqueda = NULL;
  gtk_tree_model_get(m, it, COL_BUSQUEDA, &busqueda, -1);
  gchar *aguja = g_ascii_strdown(texto, -1);
  gboolean vale = busqueda && strstr(busqueda, aguja) != NULL;
  g_free(busqueda);
  g_free(aguja);
  return vale;
}

/* ---------------- Carátula, karaoke y avisos ---------------- */
typedef struct {
  gint64 t;
  gchar *texto;
} LineaLetra;

static gboolean ocultar_al_cerrar(GtkWidget *w, GdkEvent *ev, gpointer datos)
{
  (void)ev;
  (void)datos;
  gtk_widget_hide(w);
  return TRUE;
}

static void notificar_pista(void)
{
  if (!avisos_activos || modo_autotest || !titulo_actual || !*titulo_actual)
    return;
  gchar *cuerpo = (artista_actual && *artista_actual)
      ? g_strdup_printf("%s - %s", artista_actual, titulo_actual)
      : g_strdup(titulo_actual);
  gchar *qa = g_shell_quote("Aria Player");
  gchar *qb = g_shell_quote(cuerpo);
  gchar *cmd = g_strdup_printf("notify-send -a Aria Player -i audio-x-generic %s %s",
                               qa, qb);
  g_spawn_command_line_async(cmd, NULL);
  g_free(cmd);
  g_free(qa);
  g_free(qb);
  g_free(cuerpo);
}

static gchar *buscar_portada(const char *carpeta)
{
  static const char *nombres[] = {
    "cover.jpg", "folder.jpg", "front.jpg", "album.jpg", "albumart.jpg",
    "cover.png", "folder.png", "front.png", "album.png", NULL
  };
  for (int i = 0; nombres[i]; i++) {
    gchar *ruta = g_build_filename(carpeta, nombres[i], NULL);
    if (g_file_test(ruta, G_FILE_TEST_IS_REGULAR))
      return ruta;
    g_free(ruta);
  }
  return NULL;
}

static void poner_caratula_pixbuf(GdkPixbuf *pb)
{
  if (!imagen_caratula || !pb)
    return;
  gint an = gdk_pixbuf_get_width(pb);
  gint al = gdk_pixbuf_get_height(pb);
  gdouble f = 300.0 / (gdouble)(an > al ? an : al);
  if (f > 1.0)
    f = 1.0;
  GdkPixbuf *esc = gdk_pixbuf_scale_simple(pb, MAX(1, (gint)(an * f)),
                                           MAX(1, (gint)(al * f)),
                                           GDK_INTERP_BILINEAR);
  if (esc) {
    gtk_image_set_from_pixbuf(GTK_IMAGE(imagen_caratula), esc);
    g_object_unref(esc);
  }
}

static void actualizar_caratula(void)
{
  if (!imagen_caratula)
    return;
  gtk_image_clear(GTK_IMAGE(imagen_caratula));
  if (!uri_actual || !g_str_has_prefix(uri_actual, "file://"))
    return;
  gchar *ruta = g_filename_from_uri(uri_actual, NULL, NULL);
  if (!ruta)
    return;

  /* Primero la imagen incrustada en la etiqueta, después la de la carpeta */
  Etiquetas *et = leer_etiquetas(ruta);
  if (et && et->caratula && et->caratula->len > 0) {
    GdkPixbufLoader *ld = gdk_pixbuf_loader_new();
    GError *e = NULL;
    if (gdk_pixbuf_loader_write(ld, et->caratula->data, et->caratula->len, &e) &&
        gdk_pixbuf_loader_close(ld, &e)) {
      GdkPixbuf *pb = gdk_pixbuf_loader_get_pixbuf(ld);
      if (pb)
        poner_caratula_pixbuf(pb);
    }
    if (e)
      g_error_free(e);
    g_object_unref(ld);
  }
  etiquetas_liberar(et);

  if (!gtk_image_get_storage_type(GTK_IMAGE(imagen_caratula))) {
    gchar *carpeta = g_path_get_dirname(ruta);
    gchar *portada = buscar_portada(carpeta);
    if (portada) {
      GError *e = NULL;
      GdkPixbuf *pb = gdk_pixbuf_new_from_file(portada, &e);
      if (pb) {
        poner_caratula_pixbuf(pb);
        g_object_unref(pb);
      }
      if (e)
        g_error_free(e);
      g_free(portada);
    }
    g_free(carpeta);
  }
  g_free(ruta);
}

static void mostrar_caratula(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  if (!ventana_caratula) {
    ventana_caratula = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(ventana_caratula), "Aria Player - Carátula");
    gtk_window_set_default_size(GTK_WINDOW(ventana_caratula), 320, 320);
    imagen_caratula = gtk_image_new();
    gtk_container_add(GTK_CONTAINER(ventana_caratula), imagen_caratula);
    g_signal_connect(ventana_caratula, "delete-event",
                     G_CALLBACK(ocultar_al_cerrar), NULL);
  }
  actualizar_caratula();
  gtk_widget_show_all(ventana_caratula);
}

static void letra_limpiar(void)
{
  if (!letra_lineas)
    return;
  for (guint i = 0; i < letra_lineas->len; i++) {
    LineaLetra *l = g_ptr_array_index(letra_lineas, i);
    g_free(l->texto);
    g_free(l);
  }
  g_ptr_array_set_size(letra_lineas, 0);
}

static gint comparar_letra(gconstpointer a, gconstpointer b)
{
  const LineaLetra *x = *(const LineaLetra *const *)a;
  const LineaLetra *y = *(const LineaLetra *const *)b;
  if (x->t < y->t) return -1;
  if (x->t > y->t) return 1;
  return 0;
}

static void cargar_letra(const char *uri)
{
  if (!letra_lineas)
    letra_lineas = g_ptr_array_new();
  letra_limpiar();
  if (!uri || !g_str_has_prefix(uri, "file://"))
    return;
  gchar *ruta = g_filename_from_uri(uri, NULL, NULL);
  if (!ruta)
    return;
  gchar *sin = g_strdup(ruta);
  gchar *punto = strrchr(sin, '.');
  if (punto)
    *punto = '\0';
  gchar *lrc = g_strconcat(sin, ".lrc", NULL);
  gchar *mayus = g_strconcat(sin, ".LRC", NULL);
  const gchar *elegido = g_file_test(lrc, G_FILE_TEST_IS_REGULAR) ? lrc
      : (g_file_test(mayus, G_FILE_TEST_IS_REGULAR) ? mayus : NULL);
  if (elegido) {
    gchar *cont = NULL;
    gsize largo = 0;
    if (g_file_get_contents(elegido, &cont, &largo, NULL)) {
      gchar **lineas = g_strsplit(cont, "\n", -1);
      for (int i = 0; lineas[i]; i++) {
        gchar *l = g_strstrip(lineas[i]);
        if (!*l)
          continue;
        while (*l == '[') {
          gchar *fin = strchr(l, ']');
          if (!fin)
            break;
          gint mm = 0, ss = 0, cs = 0;
          if (sscanf(l + 1, "%d:%d.%d", &mm, &ss, &cs) >= 2) {
            gint64 t = (gint64)(mm * 60 + ss) * GST_SECOND +
                       (gint64)cs * 10 * GST_SECOND / 1000;
            gchar *txt = g_strdup(fin + 1);
            g_strstrip(txt);
            LineaLetra *nl = g_new0(LineaLetra, 1);
            nl->t = t;
            nl->texto = txt;
            g_ptr_array_add(letra_lineas, nl);
          }
          l = fin + 1;
          while (*l == ' ')
            l++;
        }
      }
      g_strfreev(lineas);
      g_free(cont);
    }
  }
  g_ptr_array_sort(letra_lineas, comparar_letra);
  g_free(lrc);
  g_free(mayus);
  g_free(sin);
  g_free(ruta);
}

static void actualizar_karaoke(void)
{
  if (!ventana_karaoke || !etiqueta_karaoke ||
      !gtk_widget_get_visible(ventana_karaoke))
    return;
  if (!letra_lineas || letra_lineas->len == 0) {
    gtk_label_set_markup(GTK_LABEL(etiqueta_karaoke),
        "<span size='large' color='#8d9bab'>Sin letra.</span>\n\n"
        "<span size='small'>Pon un archivo .lrc junto a la canción.</span>");
    return;
  }
  gint actual = -1;
  for (guint i = 0; i < letra_lineas->len; i++) {
    LineaLetra *l = g_ptr_array_index(letra_lineas, i);
    if (l->t <= posicion_ns)
      actual = (gint)i;
    else
      break;
  }
  gchar *esc_prev = NULL, *esc_act = NULL, *esc_prox = NULL;
  if (actual > 0) {
    LineaLetra *l = g_ptr_array_index(letra_lineas, actual - 1);
    esc_prev = g_markup_escape_text(l->texto, -1);
  }
  if (actual >= 0) {
    LineaLetra *l = g_ptr_array_index(letra_lineas, actual);
    esc_act = g_markup_escape_text(l->texto, -1);
  }
  if (actual + 1 < (gint)letra_lineas->len) {
    LineaLetra *l = g_ptr_array_index(letra_lineas, actual + 1);
    esc_prox = g_markup_escape_text(l->texto, -1);
  }
  gchar *texto = g_strdup_printf(
      "<span size='medium' color='#8d9bab'>%s</span>\n\n"
      "<span size='x-large' weight='bold' color='#ffe066'>%s</span>\n\n"
      "<span size='medium' color='#8d9bab'>%s</span>",
      esc_prev ? esc_prev : "", esc_act ? esc_act : "...",
      esc_prox ? esc_prox : "");
  gtk_label_set_markup(GTK_LABEL(etiqueta_karaoke), texto);
  g_free(texto);
  g_free(esc_prev);
  g_free(esc_act);
  g_free(esc_prox);
}

static void mostrar_karaoke(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  if (!ventana_karaoke) {
    ventana_karaoke = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(ventana_karaoke), "Aria Player - Karaoke");
    gtk_window_set_default_size(GTK_WINDOW(ventana_karaoke), 480, 230);
    etiqueta_karaoke = gtk_label_new(NULL);
    gtk_label_set_line_wrap(GTK_LABEL(etiqueta_karaoke), TRUE);
    gtk_label_set_justify(GTK_LABEL(etiqueta_karaoke), GTK_JUSTIFY_CENTER);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), etiqueta_karaoke);
    gtk_container_add(GTK_CONTAINER(ventana_karaoke), scroll);
    g_signal_connect(ventana_karaoke, "delete-event",
                     G_CALLBACK(ocultar_al_cerrar), NULL);
  }
  cargar_letra(uri_actual);
  gtk_widget_show_all(ventana_karaoke);
  actualizar_karaoke();
}

/* Prepara artista, avisos, letra y carátula de la pista nueva */
static void preparar_pista_nueva(const char *uri)
{
  g_free(artista_actual);
  artista_actual = NULL;
  if (uri && g_str_has_prefix(uri, "file://")) {
    gchar *ruta = g_filename_from_uri(uri, NULL, NULL);
    if (ruta) {
      Etiquetas *et = leer_etiquetas(ruta);
      if (et && et->artista && *et->artista)
        artista_actual = g_strdup(et->artista);
      etiquetas_liberar(et);
      g_free(ruta);
    }
  }
  notificar_pista();
  cargar_letra(uri);
  actualizar_caratula();
  actualizar_karaoke();
}

/* ---------------- Vídeo con gtksink ---------------- */
static void preparar_video(void)
{
  if (!playbin || !fn_parse_launch || sumidero_video)
    return;
  sumidero_video = fn_parse_launch("gtksink sync=true", NULL);
  if (!sumidero_video)
    return;
  GtkWidget *wv = NULL;
  g_object_get(sumidero_video, "widget", &wv, NULL);
  if (!wv) {
    g_object_unref(sumidero_video);
    sumidero_video = NULL;
    return;
  }
  ventana_video = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(ventana_video), "Aria Player - Vídeo");
  gtk_window_set_default_size(GTK_WINDOW(ventana_video), 640, 380);
  gtk_container_add(GTK_CONTAINER(ventana_video), wv);
  g_signal_connect(ventana_video, "delete-event",
                   G_CALLBACK(ocultar_al_cerrar), NULL);
  g_object_set(playbin, "video-sink", sumidero_video, NULL);
  gtk_widget_show_all(ventana_video);
  gtk_widget_hide(ventana_video);
}

static void actualizar_video(const char *uri)
{
  if (!ventana_video)
    return;
  gboolean video = FALSE;
  if (uri && g_str_has_prefix(uri, "file://")) {
    gchar *ruta = g_filename_from_uri(uri, NULL, NULL);
    if (ruta) {
      video = es_video_archivo(ruta);
      g_free(ruta);
    }
  } else if (uri) {
    video = es_video_archivo(uri);
  }
  if (video)
    gtk_widget_show_all(ventana_video);
  else
    gtk_widget_hide(ventana_video);
}

/* ---------------- Reproducción ---------------- */
static void refrescar_etiqueta_pista(void)
{
  gtk_label_set_text(GTK_LABEL(etiqueta_pista),
                     titulo_actual ? titulo_actual : "Sin canción");
}

static void detener(void)
{
  if (playbin && fn_set_state)
    fn_set_state(playbin, GST_STATE_READY);
  reproduciendo = FALSE;
  if (ventana_video)
    gtk_widget_hide(ventana_video);
  posicion_ns = 0;
  gtk_button_set_label(GTK_BUTTON(boton_play), "▶  Reproducir");
  if (etiqueta_tiempo)
    gtk_label_set_text(GTK_LABEL(etiqueta_tiempo), "0:00 / 0:00");
  if (escala_pos) {
    cambiando_escala = TRUE;
    gtk_range_set_value(GTK_RANGE(escala_pos), 0);
    cambiando_escala = FALSE;
  }
}

static void reproducir_uri(const char *uri, const char *titulo)
{
  if (!playbin || !fn_set_state || !uri)
    return;

  g_free(uri_actual);
  uri_actual = g_strdup(uri);
  g_free(titulo_actual);
  titulo_actual = g_strdup(titulo ? titulo : uri);

  duracion_ns = 0;
  posicion_ns = 0;
  g_object_set(playbin, "uri", uri, NULL);
  fn_set_state(playbin, GST_STATE_PLAYING);
  reproduciendo = TRUE;
  actualizar_video(uri);
  preparar_pista_nueva(uri);

  refrescar_etiqueta_pista();
  if (!modo_autotest)
    historial_anadir(uri_actual, titulo_actual);
  gtk_button_set_label(GTK_BUTTON(boton_play), "❚❚  Pausa");
  gtk_label_set_text(GTK_LABEL(etiqueta_tiempo), "0:00 / 0:00");
}

static void reproducir_fila(GtkTreeIter *fila)
{
  gchar *uri = NULL, *titulo = NULL;
  gtk_tree_model_get(GTK_TREE_MODEL(filtro), fila, COL_URI, &uri,
                     COL_TITULO, &titulo, -1);
  if (uri)
    reproducir_uri(uri, titulo);
  g_free(uri);
  g_free(titulo);
}

/* Siguiente o anterior. manual=TRUE da la vuelta al llegar al final. */
static void avanzar(int paso, gboolean manual)
{
  GtkTreeIter actual, destino;
  gboolean hay = FALSE;

  if (!modelo || gtk_tree_model_iter_n_children(GTK_TREE_MODEL(filtro), NULL) == 0)
    return;

  int total = gtk_tree_model_iter_n_children(GTK_TREE_MODEL(filtro), NULL);

  /* Lo que está en cola va antes que la pista siguiente normal */
  if (paso > 0 && cola_siguiente && !g_queue_is_empty(cola_siguiente)) {
    gchar *u = g_queue_pop_head(cola_siguiente);
    gchar *base = g_path_get_basename(u);
    reproducir_uri(u, base);
    g_free(base);
    g_free(u);
    return;
  }

  /* Aleatorio: salta a una pista cualquiera de la lista visible */
  if (aleatorio && paso > 0 && total > 1) {
    for (int intento = 0; intento < 8; intento++) {
      GtkTreePath *p = gtk_tree_path_new_from_indices(g_random_int_range(0, total), -1);
      GtkTreeIter it;
      if (gtk_tree_model_get_iter(GTK_TREE_MODEL(filtro), &it, p)) {
        gchar *u = NULL;
        gtk_tree_model_get(GTK_TREE_MODEL(filtro), &it, COL_URI, &u, -1);
        gboolean igual = uri_actual && g_strcmp0(u, uri_actual) == 0;
        g_free(u);
        if (!igual || intento == 7) {
          reproducir_fila(&it);
          gtk_tree_path_free(p);
          return;
        }
      }
      gtk_tree_path_free(p);
    }
  }

  if (uri_actual && iter_de_uri(GTK_TREE_MODEL(filtro), uri_actual, &actual)) {
    if (paso > 0) {
      hay = gtk_tree_model_iter_next(GTK_TREE_MODEL(filtro), &actual);
      if (!hay && manual)
        hay = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &actual);
    } else {
      GtkTreePath *camino = gtk_tree_model_get_path(GTK_TREE_MODEL(filtro), &actual);
      GtkTreeIter previo;
      gboolean hay_previo = FALSE;
      if (gtk_tree_path_prev(camino)) {
        hay_previo = gtk_tree_model_get_iter(GTK_TREE_MODEL(filtro), &previo, camino);
      }
      gtk_tree_path_free(camino);
      if (hay_previo) {
        actual = previo;
        hay = TRUE;
      } else if (manual) {
        gint n = gtk_tree_model_iter_n_children(GTK_TREE_MODEL(filtro), NULL);
        GtkTreePath *ultimo = gtk_tree_path_new_from_indices(n - 1, -1);
        hay = gtk_tree_model_get_iter(GTK_TREE_MODEL(filtro), &actual, ultimo);
        gtk_tree_path_free(ultimo);
      }
    }
  } else {
    hay = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &actual);
  }

  if (hay) {
    destino = actual;
    reproducir_fila(&destino);
  } else if (repetir && total > 0) {
    GtkTreeIter primera;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
      reproducir_fila(&primera);
  } else {
    detener();
  }
}

static gboolean actualizar_ui_pista(gpointer datos)
{
  (void)datos;
  refrescar_etiqueta_pista();
  if (!modo_autotest && uri_actual && titulo_actual)
    historial_anadir(uri_actual, titulo_actual);
  if (boton_play)
    gtk_button_set_label(GTK_BUTTON(boton_play), "❚❚  Pausa");
  if (etiqueta_tiempo)
    gtk_label_set_text(GTK_LABEL(etiqueta_tiempo), "0:00 / 0:00");
  preparar_pista_nueva(uri_actual);
  return G_SOURCE_REMOVE;
}

static gboolean detener_idle(gpointer datos)
{
  (void)datos;
  detener();
  return G_SOURCE_REMOVE;
}

static void al_terminar_pista(GstElement *el, gpointer datos)
{
  (void)el;
  (void)datos;

  /* Primero lo que el usuario puso en cola */
  if (cola_siguiente && !g_queue_is_empty(cola_siguiente)) {
    gchar *u = g_queue_pop_head(cola_siguiente);
    g_free(uri_actual);
    uri_actual = g_strdup(u);
    g_free(titulo_actual);
    titulo_actual = g_strdup(u);
    duracion_ns = 0;
    posicion_ns = 0;
    reproduciendo = TRUE;
    g_object_set(playbin, "uri", u, NULL);
    g_free(u);
    g_idle_add(actualizar_ui_pista, NULL);
    return;
  }

  GtkTreeIter actual, destino;
  gboolean hay = FALSE;

  if (uri_actual && iter_de_uri(GTK_TREE_MODEL(filtro), uri_actual, &actual)) {
    if (gtk_tree_model_iter_next(GTK_TREE_MODEL(filtro), &actual)) {
      destino = actual;
      hay = TRUE;
    } else if (repetir) {
      hay = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &destino);
    }
  } else {
    hay = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &destino);
  }

  if (!hay) {
    g_idle_add(detener_idle, NULL);
    return;
  }

  gchar *uri = NULL, *titulo = NULL;
  gtk_tree_model_get(GTK_TREE_MODEL(filtro), &destino, COL_URI, &uri,
                     COL_TITULO, &titulo, -1);
  if (!uri) {
    g_idle_add(detener_idle, NULL);
    return;
  }

  g_free(uri_actual);
  uri_actual = g_strdup(uri);
  g_free(titulo_actual);
  titulo_actual = g_strdup(titulo ? titulo : uri);

  duracion_ns = 0;
  posicion_ns = 0;
  reproduciendo = TRUE;
  /* se cambia el URI en este mismo hilo para que la transicion sea continua */
  g_object_set(playbin, "uri", uri, NULL);
  actualizar_video(uri);

  g_free(uri);
  g_free(titulo);

  g_idle_add(actualizar_ui_pista, NULL);
}

/* ---------------- Botones y callbacks de la app ---------------- */
static void cb_play_pausa(GtkWidget *w, gpointer datos);
static void cb_parar(GtkWidget *w, gpointer datos);
static void cb_anterior(GtkWidget *w, gpointer datos);
static void cb_siguiente(GtkWidget *w, gpointer datos);
static void cb_agregar_archivos(GtkWidget *w, gpointer datos);
static void cb_agregar_carpeta(GtkWidget *w, gpointer datos);
static void cb_menu_add(GtkWidget *w, gpointer datos);
static void cb_mostrar_eq(GtkWidget *w, gpointer datos);
static void cb_milkdrop(GtkWidget *w, gpointer datos);
static void cb_biblioteca(GtkWidget *w, gpointer datos);

/* ---------------- Skin de Aria Player ---------------- */
static void skin_refrescar(void)
{
  if (skin.activa && area_skin)
    gtk_widget_queue_draw(area_skin);
}

static gchar *buscar_archivo(const char *carpeta, const char *buscado)
{
  gchar *ruta = g_build_filename(carpeta, buscado, NULL);
  if (g_file_test(ruta, G_FILE_TEST_IS_REGULAR))
    return ruta;
  g_free(ruta);

  GDir *d = g_dir_open(carpeta, 0, NULL);
  if (!d)
    return NULL;
  const gchar *n;
  gchar *encontrado = NULL;
  while ((n = g_dir_read_name(d)) != NULL) {
    if (g_ascii_strcasecmp(n, buscado) == 0) {
      encontrado = g_build_filename(carpeta, n, NULL);
      break;
    }
  }
  g_dir_close(d);
  return encontrado;
}

static GdkPixbuf *cargar_bmp(const char *carpeta, const char *nombre)
{
  gchar *ruta = buscar_archivo(carpeta, nombre);
  if (!ruta)
    return NULL;
  GError *e = NULL;
  GdkPixbuf *pb = gdk_pixbuf_new_from_file(ruta, &e);
  if (e)
    g_error_free(e);
  g_free(ruta);
  return pb;
}

static void borrar_carpeta(const char *ruta)
{
  if (!ruta)
    return;
  gchar *argv[] = {"rm", "-rf", (gchar *)ruta, NULL};
  g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
}

static void skin_liberar(void)
{
  GdkPixbuf **campos[] = {
    &skin.main, &skin.cbuttons, &skin.titlebar, &skin.numbers, &skin.posbar,
    &skin.volume, &skin.shufrep, &skin.playpix, &skin.text, &skin.pledit
  };
  for (guint i = 0; i < G_N_ELEMENTS(campos); i++) {
    if (*campos[i]) {
      g_object_unref(*campos[i]);
      *campos[i] = NULL;
    }
  }
  if (skin.carpeta) {
    borrar_carpeta(skin.carpeta);
    g_free(skin.carpeta);
    skin.carpeta = NULL;
  }
  g_free(skin.raiz);
  skin.raiz = NULL;
  g_free(skin.nombre);
  skin.nombre = NULL;
  g_free(skin.fuente);
  skin.fuente = NULL;
  skin.activa = FALSE;
  skin.factor = 1;
}

static void skin_leer_colores(void)
{
  gdk_rgba_parse(&skin.color_texto, "#00FF00");
  gdk_rgba_parse(&skin.color_fondo, "#000000");
  gdk_rgba_parse(&skin.color_selec, "#0000FF");
  gdk_rgba_parse(&skin.color_actual, "#FFFFFF");

  gchar *ruta = buscar_archivo(skin.raiz ? skin.raiz : skin.carpeta, "pledit.txt");
  if (!ruta)
    return;
  gchar *txt = NULL;
  gsize largo = 0;
  if (g_file_get_contents(ruta, &txt, &largo, NULL)) {
    /* Algunas skins guardan pledit.txt en UTF-16 (con marca al principio) */
    if (largo >= 2 && (guchar)txt[0] == 0xFF && (guchar)txt[1] == 0xFE) {
      gchar *utf = g_convert(txt + 2, largo - 2, "UTF-8", "UTF-16LE", NULL, NULL, NULL);
      if (utf) {
        g_free(txt);
        txt = utf;
      }
    } else if (largo >= 2 && (guchar)txt[0] == 0xFE && (guchar)txt[1] == 0xFF) {
      gchar *utf = g_convert(txt + 2, largo - 2, "UTF-8", "UTF-16BE", NULL, NULL, NULL);
      if (utf) {
        g_free(txt);
        txt = utf;
      }
    }
    gchar **lineas = g_strsplit(txt, "\n", -1);
    for (int i = 0; lineas[i]; i++) {
      gchar *l = g_strstrip(lineas[i]);
      if (g_ascii_strncasecmp(l, "Normal=", 7) == 0)
        gdk_rgba_parse(&skin.color_texto, l + 7);
      else if (g_ascii_strncasecmp(l, "NormalBG=", 9) == 0)
        gdk_rgba_parse(&skin.color_fondo, l + 9);
      else if (g_ascii_strncasecmp(l, "SelectedBG=", 11) == 0)
        gdk_rgba_parse(&skin.color_selec, l + 11);
      else if (g_ascii_strncasecmp(l, "Current=", 8) == 0)
        gdk_rgba_parse(&skin.color_actual, l + 8);
      else if (g_ascii_strncasecmp(l, "Font=", 5) == 0) {
        g_free(skin.fuente);
        skin.fuente = g_strdup(g_strstrip(l + 5));
      }
    }
    g_strfreev(lineas);
    g_free(txt);
  }
  g_free(ruta);
}

static GdkRGBA mezclar_rgba(const GdkRGBA *a, const GdkRGBA *b, gdouble f)
{
  GdkRGBA r;
  r.red = a->red * (1.0 - f) + b->red * f;
  r.green = a->green * (1.0 - f) + b->green * f;
  r.blue = a->blue * (1.0 - f) + b->blue * f;
  r.alpha = 1.0;
  return r;
}

static void skin_poner_colores(void)
{
  if (prov_skin) {
    gtk_style_context_remove_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(prov_skin));
    g_object_unref(prov_skin);
    prov_skin = NULL;
  }
  if (!skin.activa)
    return;

  gchar *fondo = gdk_rgba_to_string(&skin.color_fondo);
  gchar *texto = gdk_rgba_to_string(&skin.color_texto);
  gchar *selec = gdk_rgba_to_string(&skin.color_selec);
  gchar *actual = gdk_rgba_to_string(&skin.color_actual);
  GdkRGBA ctl = mezclar_rgba(&skin.color_fondo, &skin.color_texto, 0.14);
  gchar *control = gdk_rgba_to_string(&ctl);
  gchar *fuente = skin.fuente ? skin.fuente : "Sans";

  GString *css = g_string_new(NULL);
  g_string_append_printf(css,
      "window, dialog { background-color: %s; color: %s; }\n"
      ".background { background-color: %s; color: %s; }\n"
      "label { color: %s; font-family: \"%s\"; }\n",
      fondo, texto, fondo, texto, texto, fuente);
  g_string_append_printf(css,
      "button { background-image: none; background-color: %s; color: %s;"
      "  border: 1px solid %s; border-radius: 5px; padding: 5px 10px;"
      "  box-shadow: none; text-shadow: none; -gtk-icon-shadow: none; }\n"
      "button:hover { background-color: %s; color: %s; }\n"
      "button:active, button:checked { background-color: %s; color: %s; }\n",
      control, texto, selec, selec, actual, selec, actual);
  g_string_append_printf(css,
      "entry, textview text { background-image: none; background-color: %s; color: %s;"
      "  border: 1px solid %s; border-radius: 5px; box-shadow: none; caret-color: %s; }\n"
      "entry:focus { border-color: %s; }\n"
      "entry selection { background-color: %s; color: %s; }\n"
      "spinbutton { background-color: %s; color: %s; border: 1px solid %s; border-radius: 5px; }\n"
      "spinbutton entry { border: none; background-color: transparent; box-shadow: none; }\n"
      "spinbutton button { background-color: transparent; border: none; box-shadow: none;"
      "  padding: 0 4px; min-height: 0; color: %s; }\n"
      "combobox button { background-color: %s; color: %s; border: 1px solid %s; }\n"
      "combobox arrow { color: %s; }\n",
      control, texto, selec, actual, actual, selec, actual,
      control, texto, selec, texto, control, texto, selec, actual);
  g_string_append_printf(css,
      "treeview { background-color: %s; color: %s; font-family: \"%s\"; }\n"
      "treeview:selected { background-color: %s; color: %s; }\n"
      "listbox { background-color: %s; color: %s; }\n"
      "listbox row { background-image: none; background-color: %s; color: %s; }\n"
      "listbox row:hover { background-color: %s; color: %s; }\n"
      "listbox row:selected { background-color: %s; color: %s; }\n",
      fondo, texto, fuente, selec, actual,
      fondo, texto, fondo, texto, selec, actual, selec, actual);
  g_string_append_printf(css,
      "scale trough { background-color: %s; border-radius: 4px; }\n"
      "scale highlight { background-color: %s; border-radius: 4px; }\n"
      "scale slider { background-color: %s; border: 1px solid %s; }\n"
      "scale value { color: %s; }\n"
      "checkbutton, radiobutton { color: %s; }\n"
      "checkbutton check, radiobutton radio { background-image: none; background-color: %s;"
      "  border: 1px solid %s; }\n"
      "checkbutton check:checked, radiobutton radio:checked { background-color: %s; color: %s; }\n"
      "separator { background-color: %s; min-height: 1px; }\n"
      "scrolledwindow { background-color: %s; }\n"
      "scrollbar { background-color: %s; border: none; }\n"
      "scrollbar slider { background-color: %s; border-radius: 4px; min-width: 6px; min-height: 6px; }\n",
      control, actual, texto, selec, texto, texto, control, selec, actual, fondo,
      selec, fondo, fondo, selec);
  g_string_append_printf(css,
      "menu, .menu, .context-menu { background-color: %s; color: %s;"
      "  border: 1px solid %s; padding: 4px; }\n"
      "menu menuitem { background-image: none; color: %s; padding: 4px 8px; }\n"
      "menu menuitem label { color: %s; }\n"
      "menu menuitem:hover { background-color: %s; color: %s; }\n"
      "menu menuitem:hover label { color: %s; }\n"
      "menu separator { background-color: %s; min-height: 1px; margin: 3px 0; }\n"
      "tooltip, tooltip.background { background-color: %s; color: %s; border: 1px solid %s; }\n"
      "tooltip label { color: %s; }\n",
      fondo, texto, selec, texto, texto, selec, actual, actual, selec,
      fondo, texto, selec, texto);

  prov_skin = gtk_css_provider_new();
  gtk_css_provider_load_from_data(prov_skin, css->str, -1, NULL);
  gtk_style_context_add_provider_for_screen(
      gdk_screen_get_default(), GTK_STYLE_PROVIDER(prov_skin),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
  g_string_free(css, TRUE);
  g_free(fondo);
  g_free(texto);
  g_free(selec);
  g_free(actual);
  g_free(control);
}

/* Las skins suelen traer los BMP dentro de una carpeta: se busca donde está main.bmp */
static gchar *carpeta_con_main(const char *raiz, int nivel)
{
  gchar *prueba = buscar_archivo(raiz, "main.bmp");
  if (prueba) {
    g_free(prueba);
    return g_strdup(raiz);
  }
  if (nivel <= 0)
    return NULL;

  GDir *d = g_dir_open(raiz, 0, NULL);
  if (!d)
    return NULL;
  const gchar *n;
  gchar *hallado = NULL;
  while ((n = g_dir_read_name(d)) != NULL) {
    gchar *sub = g_build_filename(raiz, n, NULL);
    if (g_file_test(sub, G_FILE_TEST_IS_DIR))
      hallado = carpeta_con_main(sub, nivel - 1);
    g_free(sub);
    if (hallado)
      break;
  }
  g_dir_close(d);
  return hallado;
}

static gboolean skin_cargar(const char *ruta, gchar **error)
{
  gchar *tmp = g_dir_make_tmp("aria_skin_XXXXXX", NULL);
  if (!tmp) {
    *error = g_strdup("no pude crear una carpeta temporal");
    return FALSE;
  }

  gchar *argv[] = {"unzip", "-o", "-q", (gchar *)ruta, "-d", tmp, NULL};
  gint estado = -1;
  gboolean lanzado = g_spawn_sync(
      NULL, argv, NULL,
      G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
      NULL, NULL, NULL, NULL, &estado, NULL);
  if (!lanzado || estado != 0) {
    *error = g_strdup("no pude descomprimir la skin. Instala el programa 'unzip'.");
    borrar_carpeta(tmp);
    g_free(tmp);
    return FALSE;
  }

  gchar *datos = carpeta_con_main(tmp, 2);
  if (!datos) {
    *error = g_strdup("no tiene main.bmp: no es una skin clásica de Aria Player");
    borrar_carpeta(tmp);
    g_free(tmp);
    return FALSE;
  }

  skin_liberar();
  skin.carpeta = tmp;
  skin.raiz = datos;
  skin.main = cargar_bmp(datos, "main.bmp");
  skin.cbuttons = cargar_bmp(datos, "cbuttons.bmp");
  skin.titlebar = cargar_bmp(datos, "titlebar.bmp");
  skin.numbers = cargar_bmp(datos, "numbers.bmp");
  skin.posbar = cargar_bmp(datos, "posbar.bmp");
  skin.volume = cargar_bmp(datos, "volume.bmp");
  skin.shufrep = cargar_bmp(datos, "shufrep.bmp");
  skin.playpix = cargar_bmp(datos, "playpix.bmp");
  skin.text = cargar_bmp(datos, "text.bmp");
  skin.pledit = cargar_bmp(datos, "pledit.bmp");
  skin.playpaus = cargar_bmp(datos, "playpaus.bmp");
  skin.eqmain = cargar_bmp(datos, "eqmain.bmp");

  /* Las skins Bento se generan al doble: se detectan por el ancho de main.bmp */
  skin.factor = 1;
  if (skin.main && gdk_pixbuf_get_width(skin.main) == 2 * SKIN_ANCHO &&
      gdk_pixbuf_get_height(skin.main) == 2 * 116)
    skin.factor = 2;

  skin.activa = TRUE;

  gchar *base = g_path_get_basename(ruta);
  gchar *punto = g_strrstr(base, ".");
  if (punto)
    *punto = '\0';
  skin.nombre = g_strdup(base);
  g_free(base);

  skin_leer_colores();
  return TRUE;
}

/* ------------------------- Dibujo de la skin ------------------------- */
static void pintar_trozo(cairo_t *cr, GdkPixbuf *pb, int sx, int sy, int sw, int sh,
                         int dx, int dy)
{
  if (!pb)
    return;
  if (sx < 0 || sy < 0 || sw <= 0 || sh <= 0)
    return;
  /* Con skin al doble (factor 2) las coordenadas siguen en unidades de 1x */
  gint f = skin.factor > 0 ? skin.factor : 1;
  sx *= f;
  sy *= f;
  sw *= f;
  sh *= f;
  if (sx + sw > gdk_pixbuf_get_width(pb) || sy + sh > gdk_pixbuf_get_height(pb))
    return;
  GdkPixbuf *trozo = gdk_pixbuf_new_subpixbuf(pb, sx, sy, sw, sh);
  cairo_save(cr);
  cairo_translate(cr, dx, dy);
  if (f > 1)
    cairo_scale(cr, 1.0 / f, 1.0 / f);
  gdk_cairo_set_source_pixbuf(cr, trozo, 0, 0);
  /* Escalado sin interpolación solo si no hay correspondencia 1:1 de píxeles */
  cairo_pattern_t *patron = cairo_get_source(cr);
  if (patron && fabs(ui_escala - 1.0) > 0.005 && !(f > 1 && fabs(ui_escala - f) < 0.005))
    cairo_pattern_set_filter(patron, CAIRO_FILTER_NEAREST);
  cairo_paint(cr);
  cairo_restore(cr);
  g_object_unref(trozo);
}

static void texto_skin(cairo_t *cr, const char *texto, double x, double y,
                       double ancho, const char *fuente, gboolean elipse)
{
  if (!texto || !*texto)
    return;
  gdouble s = ui_escala > 0.05 ? ui_escala : 1.0;
  /* Texto nítido: se dibuja en píxeles reales, sin escalar el glifo */
  cairo_save(cr);
  cairo_translate(cr, x, y);
  cairo_scale(cr, 1.0 / s, 1.0 / s);
  PangoLayout *l = pango_cairo_create_layout(cr);
  PangoFontDescription *fd = pango_font_description_from_string(fuente);
  gint tam = pango_font_description_get_size(fd);
  if (tam > 0)
    pango_font_description_set_size(fd, (gint)(tam * s + 0.5));
  pango_layout_set_font_description(l, fd);
  pango_layout_set_text(l, texto, -1);
  if (elipse) {
    pango_layout_set_width(l, (int)(ancho * s * PANGO_SCALE));
    pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
  }
  cairo_set_source_rgba(cr, skin.color_texto.red, skin.color_texto.green,
                        skin.color_texto.blue, 1.0);
  cairo_move_to(cr, 0, 0);
  pango_cairo_show_layout(cr, l);
  pango_font_description_free(fd);
  g_object_unref(l);
  cairo_restore(cr);
}

/* Texto con la fuente de text.bmp: 31 columnas de 5x6 por fila */
static gboolean texto_bmp_celda(gunichar c, int *col, int *fila)
{
  if (c >= 'a' && c <= 'z') { *col = c - 'a'; *fila = 0; return TRUE; }
  if (c >= 'A' && c <= 'Z') { *col = c - 'A'; *fila = 0; return TRUE; }
  if (c >= '0' && c <= '9') { *col = c - '0'; *fila = 1; return TRUE; }
  switch (c) {
    case '"': *col = 26; *fila = 0; return TRUE;
    case '@': *col = 27; *fila = 0; return TRUE;
    case ' ': *col = 30; *fila = 0; return TRUE;
    case '.': *col = 11; *fila = 1; return TRUE;
    case ':': *col = 12; *fila = 1; return TRUE;
    case '(': *col = 13; *fila = 1; return TRUE;
    case ')': *col = 14; *fila = 1; return TRUE;
    case '-': *col = 15; *fila = 1; return TRUE;
    case '\'': *col = 16; *fila = 1; return TRUE;
    case '!': *col = 17; *fila = 1; return TRUE;
    case '_': *col = 18; *fila = 1; return TRUE;
    case '+': *col = 19; *fila = 1; return TRUE;
    case '\\': *col = 20; *fila = 1; return TRUE;
    case '/': *col = 21; *fila = 1; return TRUE;
    case '[': case '<': case '{': *col = 22; *fila = 1; return TRUE;
    case ']': case '>': case '}': *col = 23; *fila = 1; return TRUE;
    case '^': *col = 24; *fila = 1; return TRUE;
    case '&': *col = 25; *fila = 1; return TRUE;
    case '%': *col = 26; *fila = 1; return TRUE;
    case ',': *col = 27; *fila = 1; return TRUE;
    case '=': *col = 28; *fila = 1; return TRUE;
    case '$': *col = 29; *fila = 1; return TRUE;
    case '#': *col = 30; *fila = 1; return TRUE;
    case '?': *col = 3; *fila = 2; return TRUE;
    case '*': *col = 4; *fila = 2; return TRUE;
  }
  return FALSE;
}

static void pintar_texto_bmp(cairo_t *cr, const char *t, int x, int y, int ancho)
{
  if (!skin.text || !t)
    return;
  int cx = x;
  for (const char *p = t; *p; ) {
    gunichar c = g_utf8_get_char(p);
    p = g_utf8_next_char(p);
    int col, fila;
    if (!texto_bmp_celda(c, &col, &fila))
      continue;
    if (cx + 5 > x + ancho)
      break;
    pintar_trozo(cr, skin.text, col * 5, fila * 6, 5, 6, cx, y);
    cx += 5;
  }
}

static gint posicion_barra(int ancho_zona, int ancho_thumb)
{
  if (duracion_ns <= 0)
    return 0;
  double f = (double)posicion_ns / (double)duracion_ns;
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  return (gint)(f * (double)(ancho_zona - ancho_thumb));
}

/* Pinta un número con los dígitos de numbers.bmp (cada dígito mide 9x13) */
static void pintar_numero(cairo_t *cr, int x, int y, int valor, int digitos)
{
  if (!skin.numbers)
    return;
  if (valor < 0)
    valor = 0;
  for (int i = digitos - 1; i >= 0; i--) {
    int d = valor % 10;
    valor /= 10;
    pintar_trozo(cr, skin.numbers, d * 9, 0, 9, 13, x + i * 9, y);
  }
}

typedef struct {
  guint32 bg, mint, texto, muted;
  gboolean verde;
} PaletaBento;

static gboolean paleta_bento(PaletaBento *p)
{
  if (!skin.activa || !skin.nombre || !g_str_has_prefix(skin.nombre, "bento"))
    return FALSE;
  if (strstr(skin.nombre, "verde")) {
    p->bg = 0x04080C;
    p->mint = 0x3DF58B;
    p->texto = 0xD6FAEC;
    p->muted = 0x62A0B0;
    p->verde = TRUE;
  } else {
    p->bg = 0x0A0D12;
    p->mint = 0x7FE0C1;
    p->texto = 0xE2EAF2;
    p->muted = 0x828FA2;
    p->verde = FALSE;
  }
  return TRUE;
}

/* Etiqueta dibujada con fuente real en píxeles de pantalla (nítida a 1x y 2x) */
static void texto_dev(cairo_t *cr, const char *t, double x, double y,
                      double px, gboolean negrita, guint32 rgb, gboolean centrar)
{
  if (!t || !*t)
    return;
  gdouble s = ui_escala > 0.05 ? ui_escala : 1.0;
  cairo_save(cr);
  cairo_translate(cr, x, y);
  cairo_scale(cr, 1.0 / s, 1.0 / s);
  PangoLayout *l = pango_cairo_create_layout(cr);
  PangoFontDescription *fd = pango_font_description_new();
  pango_font_description_set_family(fd, "DejaVu Sans");
  pango_font_description_set_weight(fd, negrita ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
  pango_font_description_set_absolute_size(fd, px * s * PANGO_SCALE);
  pango_layout_set_font_description(l, fd);
  pango_layout_set_text(l, t, -1);
  if (centrar) {
    PangoRectangle ink, log;
    pango_layout_get_pixel_extents(l, &ink, &log);
    cairo_move_to(cr, -log.width / 2.0, -log.height / 2.0);
  } else {
    cairo_move_to(cr, 0, -px * s / 2.0);
  }
  cairo_set_source_rgb(cr, ((rgb >> 16) & 0xFF) / 255.0,
                       ((rgb >> 8) & 0xFF) / 255.0, (rgb & 0xFF) / 255.0);
  pango_cairo_show_layout(cr, l);
  pango_font_description_free(fd);
  g_object_unref(l);
  cairo_restore(cr);
}

static gboolean cb_dibujar_skin(GtkWidget *w, cairo_t *cr, gpointer datos)
{
  (void)w;
  (void)datos;

  if (!skin.activa || !skin.main)
    return FALSE;

  cairo_scale(cr, ui_escala, ui_escala);
  {
    /* Fondo main.bmp: con factor 2 se pinta 1:1 en pantalla 2x (nítido) */
    cairo_save(cr);
    gint f = skin.factor > 0 ? skin.factor : 1;
    if (f > 1)
      cairo_scale(cr, 1.0 / f, 1.0 / f);
    gdk_cairo_set_source_pixbuf(cr, skin.main, 0, 0);
    cairo_pattern_t *patron = cairo_get_source(cr);
    if (patron && fabs(ui_escala - 1.0) > 0.005 && f <= 1)
      cairo_pattern_set_filter(patron, CAIRO_FILTER_NEAREST);
    cairo_paint(cr);
    cairo_restore(cr);
  }

  /* Barra de título de titlebar.bmp (incluye el rótulo ARIA PLAYER) */
  pintar_trozo(cr, skin.titlebar, 27, 0, 275, 14, 0, 0);
  pintar_trozo(cr, skin.titlebar, 0, 0, 9, 9, 6, 3);    /* menú */
  pintar_trozo(cr, skin.titlebar, 9, 0, 9, 9, 244, 3);  /* minimizar */
  pintar_trozo(cr, skin.titlebar, 0, 18, 9, 9, 254, 3); /* plegar */
  pintar_trozo(cr, skin.titlebar, 18, 0, 9, 9, 264, 3); /* cerrar */
  PaletaBento pb;
  gboolean bento = paleta_bento(&pb);
  if (bento)
    texto_dev(cr, "ARIA PLAYER", 136, 7, 5.8, TRUE, pb.texto, TRUE);

  /* Modo compacto: solo la barra de título */
  if (ventana_plegada)
    return FALSE;

  /* Analizador de espectro en el hueco del visor */
  if (n_niveles_espectro > 0) {
    cairo_save(cr);
    cairo_rectangle(cr, 24, 43, 76, 16);
    cairo_clip(cr);
    cairo_set_source_rgb(cr, 0.02, 0.02, 0.02);
    cairo_paint(cr);
    cairo_pattern_t *degradado = cairo_pattern_create_linear(0, 59, 0, 43);
    cairo_pattern_add_color_stop_rgb(degradado, 0.0, 0.0, 0.85, 0.1);
    cairo_pattern_add_color_stop_rgb(degradado, 0.55, 0.9, 0.9, 0.0);
    cairo_pattern_add_color_stop_rgb(degradado, 1.0, 0.95, 0.15, 0.05);
    cairo_set_source(cr, degradado);
    gint n = n_niveles_espectro > 32 ? 32 : n_niveles_espectro;
    gdouble ancho = 76.0 / (gdouble)n;
    for (gint i = 0; i < n; i++) {
      gdouble db = niveles_espectro[i];
      gdouble f = (db + 70.0) / 70.0;
      if (f < 0.0) f = 0.0;
      if (f > 1.0) f = 1.0;
      gdouble alto = f * 16.0;
      if (alto < 1.0)
        continue;
      cairo_rectangle(cr, 24.0 + i * ancho, 59.0 - alto,
                      ancho - 0.6, alto);
      cairo_fill(cr);
    }
    cairo_pattern_destroy(degradado);
    cairo_restore(cr);
  } else if (bento) {
    /* Visor discreto en reposo para que la caja bajo el reloj no se vea vacía */
    cairo_save(cr);
    cairo_rectangle(cr, 24, 43, 76, 16);
    cairo_clip(cr);
    cairo_set_source_rgba(cr, 0.02, 0.05, 0.08, 0.85);
    cairo_paint(cr);
    cairo_set_source_rgba(cr, 0.25, 0.82, 0.68, 0.24);
    for (gint i = 0; i < 16; i++) {
      cairo_rectangle(cr, 26.0 + i * 4.5, 57.0, 3.0, 1.8);
      cairo_fill(cr);
    }
    cairo_restore(cr);
  }

  /* Título de la canción en el hueco del visor (posición de Webamp) */
  gchar *base = titulo_actual ? g_path_get_basename(titulo_actual) : NULL;
  gchar *mayus = g_ascii_strup(base ? base : "Sin canción", -1);
  if (skin.text)
    pintar_texto_bmp(cr, mayus, 111, 24, 154);
  else
    texto_skin(cr, base ? base : "Sin canción", 111, 22, 154, "Sans 7", TRUE);
  g_free(mayus);
  g_free(base);

  /* Tiempo: minutos y segundos con los números de la skin */
  gint64 seg = posicion_ns / GST_SECOND;
  if (seg < 0)
    seg = 0;
  if (bento) {
    int mm = (int)((seg / 60) % 100);
    int ss = (int)(seg % 60);
    gchar dm[3], ds[3];
    g_snprintf(dm, sizeof(dm), "%02d", mm);
    g_snprintf(ds, sizeof(ds), "%02d", ss);
    for (int i = 0; i < 2; i++) {
      gchar c1[2] = { dm[i], 0 };
      gchar c2[2] = { ds[i], 0 };
      texto_dev(cr, c1, 48 + i * 9 + 4.5, 32.5, 9.2, TRUE, pb.mint, TRUE);
      texto_dev(cr, c2, 78 + i * 9 + 4.5, 32.5, 9.2, TRUE, pb.mint, TRUE);
    }
    texto_dev(cr, ":", 72.0, 31.8, 9.2, TRUE, pb.mint, TRUE);
  } else {
    pintar_numero(cr, 48, 26, (int)(seg / 60), 2);
    pintar_numero(cr, 78, 26, (int)(seg % 60), 2);
  }

  /* Indicador de reproducción: 0 play, 9 pausa, 18 parado */
  int cuadro = 18;
  if (reproduciendo)
    cuadro = 0;
  else if (posicion_ns > 0)
    cuadro = 9;
  pintar_trozo(cr, skin.playpaus, cuadro, 0, 9, 9, 26, 28);

  /* Botones desde cbuttons.bmp (fila 0 normal, fila 18 pulsado) */
  static const int off[5] = {0, 23, 46, 69, 92};
  const Zona *zonas[5] = {&Z_PREV, &Z_PLAY, &Z_PAUSE, &Z_STOP, &Z_NEXT};
  for (int i = 0; i < 5; i++) {
    int sy = (skin_boton == i) ? 18 : 0;
    pintar_trozo(cr, skin.cbuttons, off[i], sy, 23, 18, zonas[i]->x, zonas[i]->y);
  }

  /* Barra de posición: fondo y tirador (el tirador está a partir de x=278) */
  pintar_trozo(cr, skin.posbar, 0, 0, 248, 10, Z_POS.x, Z_POS.y);
  pintar_trozo(cr, skin.posbar, 278, 0, SKIN_ANCHO_THUMB_POS, SKIN_ALTO_THUMB_POS,
               Z_POS.x + posicion_barra(Z_POS.w, SKIN_ANCHO_THUMB_POS), Z_POS.y);

  /* Volumen */
  gdouble vol = 0.8;
  if (escala_vol)
    vol = gtk_range_get_value(GTK_RANGE(escala_vol)) / 100.0;
  pintar_trozo(cr, skin.volume, 0, 0, 68, 13, Z_VOL.x, Z_VOL.y);
  pintar_trozo(cr, skin.volume, 0, 15, SKIN_ANCHO_THUMB_VOL, 13,
               Z_VOL.x + (int)(vol * (Z_VOL.w - SKIN_ANCHO_THUMB_VOL)), Z_VOL.y);

  /* SHUFFLE, REPEAT, EQ y PL desde shufrep.bmp (posiciones de Webamp) */
  gboolean rep = b_repetir && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b_repetir));
  gboolean ale = b_aleatorio && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b_aleatorio));
  pintar_trozo(cr, skin.shufrep, 28, ale ? 30 : 0, 47, 15, 164, 89);
  pintar_trozo(cr, skin.shufrep, 0, rep ? 30 : 0, 28, 15, 210, 89);
  pintar_trozo(cr, skin.shufrep, 0, 61, 23, 12, 219, 58);
  pintar_trozo(cr, skin.shufrep, 23, 61, 23, 12, 242, 58);
  if (bento) {
    texto_dev(cr, "VOL", 191, 61.5, 5.2, TRUE, pb.texto, TRUE);
    guint32 c_sh = pb.verde ? (ale ? pb.bg : pb.texto) : (ale ? pb.mint : pb.muted);
    guint32 c_rep = pb.verde ? (rep ? pb.bg : pb.texto) : (rep ? pb.mint : pb.muted);
    guint32 c_eqpl = pb.verde ? pb.texto : pb.muted;
    texto_dev(cr, "SHUFFLE", 187.5, 96.5, 4.6, TRUE, c_sh, TRUE);
    texto_dev(cr, "REP", 224, 96.5, 4.6, TRUE, c_rep, TRUE);
    texto_dev(cr, "EQ", 230.5, 64, 4.6, TRUE, c_eqpl, TRUE);
    texto_dev(cr, "PL", 253.5, 64, 4.6, TRUE, c_eqpl, TRUE);
  }

  return FALSE;
}

/* ---------------- Lista con la skin clásica (pledit.bmp) ---------------- */
#define PL_ANCHO 275
#define PL_ALTO 186
#define PL_FILA 13
#define PL_FILAS 9

static void menu_skin(GdkEventButton *ev);
static void cb_quitar(GtkWidget *w, gpointer datos);
static void cb_recortar(GtkWidget *w, gpointer datos);
static void cb_quitar_duplicados(GtkWidget *w, gpointer datos);
static void cb_vaciar(GtkWidget *w, gpointer datos);
static void cb_sel_ninguno(GtkWidget *w, gpointer datos);
static void cb_sel_invertir(GtkWidget *w, gpointer datos);
static void cb_ordenar_titulo(GtkWidget *w, gpointer datos);
static void cb_invertir_lista(GtkWidget *w, gpointer datos);
static void cb_aleatorio_lista(GtkWidget *w, gpointer datos);
static void cb_menu_rem(GtkWidget *w, gpointer datos);
static void cb_menu_sel(GtkWidget *w, gpointer datos);
static void cb_menu_misc(GtkWidget *w, gpointer datos);
static void cb_guardar_lista(GtkWidget *w, gpointer datos);
static void cb_guardar_pls(GtkWidget *w, gpointer datos);
static void cb_cargar_lista(GtkWidget *w, gpointer datos);
static void cb_info_archivo(GtkWidget *w, gpointer datos);
static void cb_saltar_tiempo(GtkWidget *w, gpointer datos);
static void cb_arrastre_recibido(GtkWidget *w, GdkDragContext *ctx, gint x, gint y,
                                 GtkSelectionData *data, guint info, guint time, gpointer datos);
static void cb_sel_todos_dummy(GtkWidget *w, gpointer datos);

static void pl_texto(cairo_t *cr, const char *t, double x, double y, double w,
                     const GdkRGBA *color, gboolean centro)
{
  if (!t || !*t)
    return;
  gdouble s = ui_escala > 0.05 ? ui_escala : 1.0;
  /* Texto nítido: se dibuja en píxeles reales, sin escalar el glifo */
  cairo_save(cr);
  cairo_translate(cr, x, y);
  cairo_scale(cr, 1.0 / s, 1.0 / s);
  PangoLayout *l = pango_cairo_create_layout(cr);
  PangoFontDescription *fd = pango_font_description_from_string(
      skin.fuente ? skin.fuente : "Sans 8");
  pango_font_description_set_absolute_size(fd, 8.0 * s * PANGO_SCALE);
  pango_layout_set_font_description(l, fd);
  pango_layout_set_text(l, t, -1);
  pango_layout_set_width(l, (int)(w * s * PANGO_SCALE));
  pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
  pango_layout_set_alignment(l, centro ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT);
  cairo_set_source_rgba(cr, color->red, color->green, color->blue, 1.0);
  cairo_move_to(cr, 0, 0);
  pango_cairo_show_layout(cr, l);
  pango_font_description_free(fd);
  g_object_unref(l);
  cairo_restore(cr);
}

static gint pl_total(void)
{
  if (!filtro)
    return 0;
  return gtk_tree_model_iter_n_children(GTK_TREE_MODEL(filtro), NULL);
}

static gboolean pl_iter(gint fila, GtkTreeIter *it)
{
  if (!filtro || fila < 0)
    return FALSE;
  GtkTreePath *p = gtk_tree_path_new_from_indices(fila, -1);
  gboolean ok = gtk_tree_model_get_iter(GTK_TREE_MODEL(filtro), it, p);
  gtk_tree_path_free(p);
  return ok;
}

static gboolean cb_dibujar_playlist(GtkWidget *w, cairo_t *cr, gpointer datos)
{
  (void)w;
  (void)datos;
  if (!skin.activa || !skin.pledit)
    return FALSE;

  cairo_scale(cr, ui_escala, ui_escala);
  cairo_set_source_rgba(cr, skin.color_fondo.red, skin.color_fondo.green,
                        skin.color_fondo.blue, 1.0);
  cairo_paint(cr);

  /* Barra de título: esquinas, centro y piezas repetidas */
  pintar_trozo(cr, skin.pledit, 0, 0, 25, 20, 0, 0);
  pintar_trozo(cr, skin.pledit, 153, 0, 25, 20, 250, 0);
  for (int x = 25; x < 250; x += 25)
    pintar_trozo(cr, skin.pledit, 127, 0, 25, 20, x, 0);
  pintar_trozo(cr, skin.pledit, 26, 0, 100, 20, 87, 0);
  PaletaBento pb;
  if (paleta_bento(&pb))
    texto_dev(cr, "PLAYLIST", 137, 11, 6.0, TRUE, pb.mint, TRUE);

  /* Bordes laterales */
  for (int y = 20; y < 148; y += 29)
    pintar_trozo(cr, skin.pledit, 0, 42, 12, 29, 0, y);
  for (int y = 20; y < 148; y += 29)
    pintar_trozo(cr, skin.pledit, 31, 42, 20, 29, 255, y);

  /* Filas de la lista */
  gint total = pl_total();
  if (pl_desplazamiento > total - PL_FILAS)
    pl_desplazamiento = total - PL_FILAS;
  if (pl_desplazamiento < 0)
    pl_desplazamiento = 0;

  for (int i = 0; i < PL_FILAS; i++) {
    GtkTreeIter it;
    if (!pl_iter(i + pl_desplazamiento, &it))
      break;
    gchar *titulo = NULL, *uri = NULL, *artista = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(filtro), &it, COL_TITULO, &titulo,
                       COL_URI, &uri, COL_ARTISTA, &artista, -1);
    gboolean actual = uri && uri_actual && strcmp(uri, uri_actual) == 0;
    gchar *dur = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(filtro), &it, COL_DURACION, &dur, -1);
    gchar *mostrar = (artista && *artista)
        ? g_strdup_printf("%s - %s", artista, titulo ? titulo : "")
        : g_strdup(titulo ? titulo : "");
    gchar *linea = g_strdup_printf("%d. %s", i + pl_desplazamiento + 1, mostrar);
    g_free(mostrar);
    g_free(artista);
    pl_texto(cr, linea, 16, 20 + i * PL_FILA + 2, 190,
             actual ? &skin.color_actual : &skin.color_texto, FALSE);
    if (dur && *dur)
      pl_texto(cr, dur, 208, 20 + i * PL_FILA + 2, 40,
               actual ? &skin.color_actual : &skin.color_texto, FALSE);
    g_free(linea);
    g_free(titulo);
    g_free(uri);
    g_free(dur);
  }

  /* Tirador del desplazamiento */
  gint visibles = total > PL_FILAS ? total - PL_FILAS : 0;
  gint ytirador = 20;
  if (visibles > 0)
    ytirador += (pl_desplazamiento * (128 - 18)) / visibles;
  pintar_trozo(cr, skin.pledit, 52, 53, 8, 18, 258, ytirador);

  /* Flechas del desplazamiento */
  pintar_trozo(cr, skin.pledit, 51, 41, 10, 10, 258, 20);
  cairo_save(cr);
  cairo_translate(cr, 258, 148);
  cairo_scale(cr, 1, -1);
  pintar_trozo(cr, skin.pledit, 51, 41, 10, 10, 0, 0);
  cairo_restore(cr);

  /* Pie: botones ADD, REM, SEL y MISC */
  pintar_trozo(cr, skin.pledit, 0, 72, 125, 38, 0, 148);
  pintar_trozo(cr, skin.pledit, 126, 72, 150, 38, 125, 148);
  static const int bx[4] = { 12, 41, 70, 99 };
  static const int sx[4] = { 0, 54, 104, 154 };
  /* tapar los restos del botón original de la piel que quedan a la derecha
     de cada botón movido: una columna de fondo por fila */
  static const int sliver[4] = { 34, 63, 92, 121 };
  static const int gapcol[4] = { 35, 64, 93, 122 };
  for (int i = 0; i < 4; i++)
    for (int yy = 0; yy < 18; yy++)
      pintar_trozo(cr, skin.pledit, gapcol[i], 80 + yy, 1, 1, sliver[i], 156 + yy);
  for (int i = 0; i < 4; i++)
    pintar_trozo(cr, skin.pledit, sx[i], 149, 22, 18, bx[i], 156);

  /* Tiempo en el hueco del pie (posición de Webamp) */
  gchar *a = formatear_tiempo(posicion_ns);
  gchar *b = formatear_tiempo(duracion_ns);
  gchar *t = g_strdup_printf("%s/%s", a, b);
  pl_texto(cr, t, 132, 158, 78, &skin.color_texto, TRUE);
  g_free(a);
  g_free(b);
  g_free(t);
  return FALSE;
}

/* Borde derecho o inferior: el gestor de ventanas empieza a estirar la ventana */
static gboolean borde_redimension(GtkWidget *w, gdouble x, gdouble y,
                                  GdkEventButton *ev, gboolean fondo)
{
  GtkAllocation a;
  gtk_widget_get_allocation(w, &a);
  gboolean derecha = x >= a.width - 5;
  gboolean abajo = fondo && y >= a.height - 5;
  if (!derecha && !abajo)
    return FALSE;

  GdkWindowEdge borde;
  if (derecha && abajo)
    borde = GDK_WINDOW_EDGE_SOUTH_EAST;
  else if (derecha)
    borde = GDK_WINDOW_EDGE_EAST;
  else
    borde = GDK_WINDOW_EDGE_SOUTH;

  gdk_window_begin_resize_drag(gtk_widget_get_window(gtk_widget_get_toplevel(w)),
                               borde, ev->button, (gint)ev->x_root,
                               (gint)ev->y_root, ev->time);
  return TRUE;
}

static gboolean cb_playlist_press(GtkWidget *w, GdkEventButton *ev, gpointer datos)
{
  (void)datos;
  if (!skin.activa)
    return FALSE;
  if (ev->button == 1 && borde_redimension(w, ev->x, ev->y, ev, TRUE))
    return TRUE;

  GdkEventButton local = *ev;
  local.x = ev->x / ui_escala;
  local.y = ev->y / ui_escala;
  ev = &local;
  if (ev->button == 3) {
    modulo_menu_activo = 2;
    menu_skin(ev);
    return TRUE;
  }
  if (ev->button != 1)
    return FALSE;

  double x = ev->x, y = ev->y;
  if (y >= 156 && y < 174) {
    if (x >= 12 && x < 34) {
      cb_menu_add(NULL, NULL);
      return TRUE;
    }
    if (x >= 41 && x < 63) {
      cb_menu_rem(NULL, NULL);
      return TRUE;
    }
    if (x >= 70 && x < 92) {
      cb_menu_sel(NULL, NULL);
      return TRUE;
    }
    if (x >= 99 && x < 121) {
      cb_menu_misc(NULL, NULL);
      return TRUE;
    }
  }

  if (x >= 12 && x < 255 && y >= 20 && y < 148) {
    gint fila = (gint)((y - 20) / PL_FILA) + pl_desplazamiento;
    GtkTreeIter it;
    if (pl_iter(fila, &it)) {
      GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
      gtk_tree_selection_select_iter(sel, &it);
      if (ev->type == GDK_2BUTTON_PRESS)
        reproducir_fila(&it);
      gtk_widget_queue_draw(area_playlist);
      return TRUE;
    }
  }

  /* Barra de desplazamiento */
  if (x >= 255 && x < 275 && y >= 20 && y < 148) {
    gint total = pl_total();
    gint visibles = total > PL_FILAS ? total - PL_FILAS : 0;
    if (y < 30) {
      /* flecha arriba */
      if (pl_desplazamiento > 0) pl_desplazamiento--;
    } else if (y >= 138) {
      /* flecha abajo */
      if (pl_desplazamiento < visibles) pl_desplazamiento++;
    } else {
      /* pista: arriba del tirador sube una página, abajo baja */
      gint ytirador = 20;
      if (visibles > 0)
        ytirador += (pl_desplazamiento * (128 - 18)) / visibles;
      if (y < ytirador)
        pl_desplazamiento -= PL_FILAS;
      else
        pl_desplazamiento += PL_FILAS;
      if (pl_desplazamiento < 0) pl_desplazamiento = 0;
      if (pl_desplazamiento > visibles) pl_desplazamiento = visibles;
    }
    gtk_widget_queue_draw(area_playlist);
    return TRUE;
  }
  return FALSE;
}

static gboolean cb_playlist_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer datos)
{
  (void)w;
  (void)datos;
  if (!skin.activa)
    return FALSE;
  if (ev->direction == GDK_SCROLL_UP || ev->direction == GDK_SCROLL_LEFT)
    pl_desplazamiento--;
  else if (ev->direction == GDK_SCROLL_DOWN || ev->direction == GDK_SCROLL_RIGHT)
    pl_desplazamiento++;
  if (pl_desplazamiento < 0)
    pl_desplazamiento = 0;
  gtk_widget_queue_draw(area_playlist);
  return TRUE;
}

static gboolean zona_tiene(const Zona *z, gdouble x, gdouble y)
{
  return x >= z->x && x < z->x + z->w && y >= z->y && y < z->y + z->h;
}

static void skin_buscar_pos(gdouble x)
{
  if (!playbin || duracion_ns <= 0)
    return;
  gdouble f = (x - Z_POS.x) / (double)(Z_POS.w - SKIN_ANCHO_THUMB_POS);
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  gint64 destino = (gint64)(f * (gdouble)duracion_ns);
  fn_seek_simple(playbin, GST_FORMAT_TIME,
                 GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, destino);
  posicion_ns = destino;
  skin_refrescar();
}

static void skin_cambiar_volumen(gdouble x)
{
  gdouble f = (x - Z_VOL.x) / (double)(Z_VOL.w - SKIN_ANCHO_THUMB_VOL);
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  aplicar_volumen(f);
  if (escala_vol) {
    cambiando_escala = TRUE;
    gtk_range_set_value(GTK_RANGE(escala_vol), f * 100.0);
    cambiando_escala = FALSE;
  }
  skin_refrescar();
}

/* ---------------- Ventana del ecualizador con la skin ---------------- */
static int eq_x_centro(int i)
{
  return eq_banda_x(i) + EQ_BANDA_ANCHO / 2;
}

static gdouble eq_y_desde_db(gdouble db)
{
  return EQ_Y_ARRIBA + (12.0 - db) / 24.0 * (EQ_Y_ABAJO - EQ_Y_ARRIBA);
}

static gboolean cb_dibujar_eq(GtkWidget *w, cairo_t *cr, gpointer datos)
{
  (void)w;
  (void)datos;

  if (!skin.activa)
    return FALSE;

  cairo_scale(cr, ui_escala, ui_escala);

  if (skin.eqmain) {
    /* Solo la parte superior de eqmain.bmp es el fondo de la ventana */
    pintar_trozo(cr, skin.eqmain, 0, 0, EQ_ANCHO, EQ_ALTO, 0, 0);
    /* Barra de título del ecualizador y su botón de cerrar */
    pintar_trozo(cr, skin.eqmain, 0, 134, EQ_ANCHO, 14, 0, 0);
    pintar_trozo(cr, skin.eqmain, 0, 116, 9, 9, 264, 3);
  } else {
    cairo_set_source_rgb(cr, 0.13, 0.15, 0.17);
    cairo_paint(cr);
  }

  if (!skin.eqmain) {
    for (int i = 0; i <= 10; i++) {
      gdouble v = (i == 0) ? eq_preamp_db : eq_bandas[i - 1];
      int x = eq_x_centro(i) - EQ_MANDO_ANCHO / 2;
      int y = (int)(eq_y_desde_db(v) - EQ_MANDO_ALTO / 2.0);
      cairo_set_source_rgba(cr, 0.85, 0.9, 1.0, 0.9);
      cairo_rectangle(cr, x, y, EQ_MANDO_ANCHO, EQ_MANDO_ALTO);
      cairo_fill(cr);
    }
    return FALSE;
  }

  /* Botones ON, AUTO y PRESETS */
  pintar_trozo(cr, skin.eqmain, 69, 119, 26, 12, 14, 18);
  pintar_trozo(cr, skin.eqmain, 95, 119, 32, 12, 40, 18);
  pintar_trozo(cr, skin.eqmain, 224, 164, 44, 12, 217, 18);
  PaletaBento pb;
  if (paleta_bento(&pb)) {
    texto_dev(cr, "EQUALIZER", 137, 7, 5.8, TRUE, pb.texto, TRUE);
    guint32 c_on = pb.verde ? pb.bg : pb.mint;
    texto_dev(cr, "ON", 27, 23.8, 4.8, TRUE, c_on, TRUE);
    texto_dev(cr, "AUTO", 56, 23.8, 4.8, TRUE, pb.texto, TRUE);
    texto_dev(cr, "PRESETS", 239, 23.8, 4.8, TRUE, pb.texto, TRUE);
  }

  /* Gráfica (sin curva): fondo estático */
  pintar_trozo(cr, skin.eqmain, 0, 294, 113, 19, 86, 17);

  /* Bandas: cada deslizador es un trozo de 15x65 de la hoja 14x2 */
  for (int i = 0; i <= 10; i++) {
    gdouble v = (i == 0) ? eq_preamp_db : eq_bandas[i - 1];
    gdouble pct = (v + 12.0) / 24.0;
    if (pct < 0) pct = 0;
    if (pct > 1) pct = 1;
    int numero = (int)(pct * 27.0 + 0.5);
    int sx = 13 + (numero % 14) * 15;
    int sy = 164 + (numero / 14) * 65;
    int bx = eq_banda_x(i);
    pintar_trozo(cr, skin.eqmain, sx, sy, EQ_BANDA_ANCHO, EQ_BANDA_ALTO,
                 bx, (int)EQ_Y_ARRIBA);
    gint ty = (gint)EQ_Y_ARRIBA + (gint)((1.0 - pct) * 51.0);
    pintar_trozo(cr, skin.eqmain, 0, 164, 11, 11, bx + 1, ty);
  }
  return FALSE;
}

static void eq_fijar(gdouble x, gdouble y)
{
  (void)x;
  gdouble v = (EQ_Y_ABAJO - y) / (EQ_Y_ABAJO - EQ_Y_ARRIBA) * 24.0 - 12.0;
  if (v < -12.0) v = -12.0;
  if (v > 12.0) v = 12.0;
  if (eq_arrastre == 0)
    eq_preamp_db = v;
  else if (eq_arrastre > 0)
    eq_bandas[eq_arrastre - 1] = v;
  aplicar_eq();
  if (area_eq)
    gtk_widget_queue_draw(area_eq);
}

static int eq_mando_en(gdouble x)
{
  int mejor = -1;
  gdouble dist = 10.0;
  for (int i = 0; i <= 10; i++) {
    gdouble d = ABS(x - eq_x_centro(i));
    if (d < dist) {
      dist = d;
      mejor = i;
    }
  }
  return mejor;
}

static int alto_base_modulos(void);
static void fijar_relacion_aspecto(gboolean activa);
static void ventana_ajustar_tamano(void);
static void cb_modulo_subir(GtkWidget *w, gpointer datos);
static void cb_modulo_bajar(GtkWidget *w, gpointer datos);

static gboolean cb_eq_press(GtkWidget *w, GdkEventButton *ev, gpointer datos)
{
  (void)w;
  (void)datos;
  if (ev->button == 3) {
    modulo_menu_activo = 1;
    menu_skin(ev);
    return TRUE;
  }
  if (ev->button != 1)
    return FALSE;
  gdouble ex = ev->x / ui_escala;
  gdouble ey = ev->y / ui_escala;
  if (ey < 14) {
    if (ex >= 264 && ex < 273) {
      /* ocultar el módulo del ecualizador */
      if (area_eq) gtk_widget_hide(area_eq);
      if (modulo_wrapper[1]) gtk_widget_hide(modulo_wrapper[1]);
      if (skin.activa)
        ventana_ajustar_tamano();
      return TRUE;
    }
    return TRUE;
  }
  int i = eq_mando_en(ex);
  if (i < 0)
    return FALSE;
  eq_arrastre = i;
  eq_fijar(ex, ey);
  return TRUE;
}

static gboolean cb_eq_motion(GtkWidget *w, GdkEventMotion *ev, gpointer datos)
{
  (void)w;
  (void)datos;
  if (eq_arrastre >= 0 && (ev->state & GDK_BUTTON1_MASK))
    eq_fijar(ev->x / ui_escala, ev->y / ui_escala);
  return FALSE;
}

static gboolean cb_eq_release(GtkWidget *w, GdkEventButton *ev, gpointer datos)
{
  (void)w;
  (void)datos;
  if (ev->button == 1)
    eq_arrastre = -1;
  return FALSE;
}

static void crear_area_eq(void)
{
  if (area_eq)
    return;
  area_eq = gtk_drawing_area_new();
  gtk_widget_set_size_request(area_eq, EQ_ANCHO, EQ_ALTO);
  gtk_widget_set_halign(area_eq, GTK_ALIGN_START);
  gtk_widget_add_events(area_eq, GDK_BUTTON_PRESS_MASK |
                                    GDK_BUTTON_RELEASE_MASK |
                                    GDK_POINTER_MOTION_MASK);
  g_signal_connect(area_eq, "draw", G_CALLBACK(cb_dibujar_eq), NULL);
  g_signal_connect(area_eq, "button-press-event", G_CALLBACK(cb_eq_press), NULL);
  g_signal_connect(area_eq, "button-release-event", G_CALLBACK(cb_eq_release), NULL);
  g_signal_connect(area_eq, "motion-notify-event", G_CALLBACK(cb_eq_motion), NULL);
}

/* ---------------- Mejora de audio ---------------- */
static void aplicar_eq(void)
{
  if (ecualizador) {
    for (int i = 0; i < 10; i++) {
      gchar *prop = g_strdup_printf("band%d", i);
      g_object_set(ecualizador, prop, eq_bandas[i], NULL);
      g_free(prop);
    }
  }
  if (preamplificador)
    g_object_set(preamplificador, "amplification",
                 pow(10.0, eq_preamp_db / 20.0), NULL);
}

static void aplicar_pan(gdouble v)
{
  if (v < -1.0) v = -1.0;
  if (v > 1.0) v = 1.0;
  balance_audio = v;
  if (panorama)
    g_object_set(panorama, "panorama", v, NULL);
}

static void aplicar_volumen(gdouble v)
{
  if (v < 0) v = 0;
  if (v > 1) v = 1;
  if (volumen_audio)
    g_object_set(volumen_audio, "volume", v, NULL);
  if (playbin)
    g_object_set(playbin, "volume", v, NULL);
}

static void alternar_silencio(void)
{
  if (silenciado) {
    aplicar_volumen(volumen_guardado);
    silenciado = FALSE;
  } else {
    volumen_guardado = escala_vol ? gtk_range_get_value(GTK_RANGE(escala_vol)) / 100.0 : 0.8;
    if (volumen_guardado <= 0.01)
      volumen_guardado = 0.8;
    aplicar_volumen(0.0);
    silenciado = TRUE;
  }
  if (escala_vol) {
    cambiando_escala = TRUE;
    gtk_range_set_value(GTK_RANGE(escala_vol), (silenciado ? 0.0 : volumen_guardado) * 100.0);
    cambiando_escala = FALSE;
  }
  skin_refrescar();
}

/* Saltar hacia delante o atrás dentro de la canción */
static void buscar_relativo(gint64 delta_ns)
{
  if (!playbin || duracion_ns <= 0)
    return;
  gint64 destino = posicion_ns + delta_ns;
  if (destino < 0)
    destino = 0;
  if (destino > duracion_ns)
    destino = duracion_ns;
  fn_seek_simple(playbin, GST_FORMAT_TIME,
                 GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, destino);
  posicion_ns = destino;
  skin_refrescar();
}

/* Preajustes del ecualizador (lo que hacía el plugin DSP SPS) */
static const char *PRESETS_NOMBRES[] = {
  "Plano", "Rock", "Pop", "Jazz", "Vocal", "Clasica", "Dance", "Graves", "Agudos", "Electronica", NULL
};

static const gdouble PRESETS_DB[10][10] = {
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {5, 4, 2, -1, -1, 1, 3, 5, 6, 7},
  {-1, 2, 4, 5, 3, 0, -1, -1, 1, 2},
  {4, 3, 1, 2, -1, -1, 0, 2, 3, 4},
  {-2, -1, 0, 2, 4, 4, 3, 1, 0, -1},
  {3, 3, 2, 1, 0, 0, 0, 1, 2, 3},
  {6, 5, 2, 0, 0, -1, -2, -1, 2, 5},
  {7, 6, 5, 3, 1, 0, -1, 1, 3, 4},
  {-2, 1, 3, 4, 5, 3, 0, -2, -1, 0},
  {5, 3, 0, -1, 2, 4, 5, 4, 2, 1}
};

static void eq_aplicar_preset(int cual)
{
  if (cual < 0)
    return;
  guint n = G_N_ELEMENTS(PRESETS_DB);
  if ((guint)cual >= n)
    return;
  gdouble suma[3] = {0, 0, 0};
  for (int i = 0; i < 10; i++) {
    eq_bandas[i] = PRESETS_DB[cual][i];
    suma[i < 3 ? 0 : (i < 7 ? 1 : 2)] += eq_bandas[i];
  }
  eq_graves = suma[0] / 3.0;
  eq_medios = suma[1] / 4.0;
  eq_agudos = suma[2] / 3.0;
  aplicar_eq();
  if (area_eq)
    gtk_widget_queue_draw(area_eq);
}

static void cb_preset(GtkComboBoxText *c, gpointer datos)
{
  (void)datos;
  eq_aplicar_preset(gtk_combo_box_get_active(GTK_COMBO_BOX(c)));
}

/* ---------------- Biblioteca (como el plugin ml_gen) ---------------- */
static GtkWidget *ventana_bib = NULL;
static GtkListStore *modelo_bib = NULL;
static GtkWidget *vista_bib = NULL;

static void bib_anadir(const char *ruta)
{
  if (!es_audio(ruta))
    return;
  gchar *uri = g_filename_to_uri(ruta, NULL, NULL);
  if (!uri)
    return;
  gchar *base = g_path_get_basename(ruta);
  gchar *minus = g_ascii_strdown(base, -1);
  GtkTreeIter it;
  gtk_list_store_append(modelo_bib, &it);
  gtk_list_store_set(modelo_bib, &it, COL_TITULO, base, COL_URI, uri,
                     COL_BUSQUEDA, minus, -1);
  g_free(uri);
  g_free(base);
  g_free(minus);
}

static void bib_escanear(const char *carpeta, int nivel, GPtrArray *salida)
{
  GDir *d = g_dir_open(carpeta, 0, NULL);
  if (!d)
    return;
  const gchar *n;
  while ((n = g_dir_read_name(d)) != NULL) {
    if (n[0] == '.')
      continue;
    gchar *ruta = g_build_filename(carpeta, n, NULL);
    if (g_file_test(ruta, G_FILE_TEST_IS_DIR)) {
      if (nivel > 0)
        bib_escanear(ruta, nivel - 1, salida);
    } else if (es_audio(ruta)) {
      g_ptr_array_add(salida, ruta);
      ruta = NULL;
    }
    g_free(ruta);
  }
  g_dir_close(d);
}

static void cb_bib_escanear(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Escanear una carpeta", GTK_WINDOW(ventana_bib), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
      "Cancelar", GTK_RESPONSE_CANCEL, "Escanear", GTK_RESPONSE_ACCEPT, NULL);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *carpeta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    GPtrArray *rutas = g_ptr_array_new_with_free_func(g_free);
    bib_escanear(carpeta, 4, rutas);
    g_ptr_array_sort(rutas, (GCompareFunc)g_strcmp0);
    gtk_list_store_clear(modelo_bib);
    for (guint i = 0; i < rutas->len; i++)
      bib_anadir((const char *)g_ptr_array_index(rutas, i));
    g_ptr_array_free(rutas, TRUE);
    g_free(carpeta);
  }
  gtk_widget_destroy(d);
}

static void cb_bib_agregar(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  gboolean era_vacia = lista_vacia();
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista_bib));
  GList *filas = gtk_tree_selection_get_selected_rows(sel, NULL);

  if (filas) {
    for (GList *l = filas; l; l = l->next) {
      GtkTreeIter it;
      if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo_bib), &it, (GtkTreePath *)l->data)) {
        gchar *uri = NULL;
        gtk_tree_model_get(GTK_TREE_MODEL(modelo_bib), &it, COL_URI, &uri, -1);
        gchar *archivo = uri ? g_filename_from_uri(uri, NULL, NULL) : NULL;
        if (archivo)
          agregar_ruta(archivo);
        g_free(archivo);
        g_free(uri);
      }
      gtk_tree_path_free((GtkTreePath *)l->data);
    }
    g_list_free(filas);
  } else {
    GtkTreeIter it;
    gboolean hay = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo_bib), &it);
    while (hay) {
      gchar *uri = NULL;
      gtk_tree_model_get(GTK_TREE_MODEL(modelo_bib), &it, COL_URI, &uri, -1);
      gchar *archivo = uri ? g_filename_from_uri(uri, NULL, NULL) : NULL;
      if (archivo)
        agregar_ruta(archivo);
      g_free(archivo);
      g_free(uri);
      hay = gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo_bib), &it);
    }
  }

  if (era_vacia && !lista_vacia()) {
    GtkTreeIter primera;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
      reproducir_fila(&primera);
  }
}

static void cb_bib_activar(GtkTreeView *v, GtkTreePath *camino,
                           GtkTreeViewColumn *col, gpointer datos)
{
  (void)v;
  (void)col;
  (void)datos;
  GtkTreeIter it;
  if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo_bib), &it, camino)) {
    gchar *uri = NULL, *titulo = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(modelo_bib), &it, COL_URI, &uri,
                       COL_TITULO, &titulo, -1);
    gchar *archivo = uri ? g_filename_from_uri(uri, NULL, NULL) : NULL;
    if (archivo) {
      agregar_ruta(archivo);
      reproducir_uri(uri, titulo);
    }
    g_free(archivo);
    g_free(uri);
    g_free(titulo);
  }
}

static void G_GNUC_UNUSED cb_biblioteca(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  if (ventana_bib) {
    gtk_widget_show_all(ventana_bib);
    gtk_window_present(GTK_WINDOW(ventana_bib));
    return;
  }

  ventana_bib = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(ventana_bib), "Biblioteca");
  gtk_window_set_default_size(GTK_WINDOW(ventana_bib), 460, 380);
  gtk_container_set_border_width(GTK_CONTAINER(ventana_bib), 8);

  GtkWidget *caja = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_container_add(GTK_CONTAINER(ventana_bib), caja);

  GtkWidget *fila = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *b_scan = gtk_button_new_with_label("Escanear carpeta...");
  GtkWidget *b_add = gtk_button_new_with_label("Añadir a la lista");
  gtk_box_pack_start(GTK_BOX(fila), b_scan, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(fila), b_add, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(caja), fila, FALSE, FALSE, 0);

  modelo_bib = gtk_list_store_new(3, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
  vista_bib = gtk_tree_view_new_with_model(GTK_TREE_MODEL(modelo_bib));
  gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(vista_bib), FALSE);
  GtkCellRenderer *r = gtk_cell_renderer_text_new();
  gtk_tree_view_append_column(GTK_TREE_VIEW(vista_bib),
      gtk_tree_view_column_new_with_attributes("Título", r, "text", COL_TITULO, NULL));
  g_signal_connect(vista_bib, "row-activated", G_CALLBACK(cb_bib_activar), NULL);

  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                 GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(scroll), vista_bib);
  gtk_box_pack_start(GTK_BOX(caja), scroll, TRUE, TRUE, 0);

  g_signal_connect(b_scan, "clicked", G_CALLBACK(cb_bib_escanear), NULL);
  g_signal_connect(b_add, "clicked", G_CALLBACK(cb_bib_agregar), NULL);

  gtk_widget_show_all(ventana_bib);
}

/* ---------------- Historial de reproducción (plugin ml_history) ---------------- */
static GtkWidget *ventana_hist = NULL;
static GtkListStore *modelo_hist = NULL;
static GtkWidget *vista_hist = NULL;

static gchar *carpeta_datos(void)
{
  gchar *dir = g_build_filename(g_get_user_data_dir(), "aria_player", NULL);
  g_mkdir_with_parents(dir, 0700);
  return dir;
}

static void historial_guardar(void)
{
  if (!modelo_hist)
    return;
  GString *s = g_string_new(NULL);
  GtkTreeIter it;
  gboolean hay = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo_hist), &it);
  while (hay) {
    gchar *t = NULL, *u = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(modelo_hist), &it, COL_TITULO, &t,
                       COL_URI, &u, -1);
    if (u)
      g_string_append_printf(s, "%s\t%s\n", u, t ? t : "");
    g_free(t);
    g_free(u);
    hay = gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo_hist), &it);
  }
  gchar *dir = carpeta_datos();
  gchar *ruta = g_build_filename(dir, "historial.txt", NULL);
  g_file_set_contents(ruta, s->str, (gssize)s->len, NULL);
  g_free(ruta);
  g_free(dir);
  g_string_free(s, TRUE);
}

static void historial_anadir(const char *uri, const char *titulo)
{
  if (!uri)
    return;
  if (!modelo_hist)
    modelo_hist = gtk_list_store_new(3, G_TYPE_STRING, G_TYPE_STRING,
                                      G_TYPE_STRING);

  /* Quita la visita anterior del mismo archivo */
  GtkTreeIter it;
  if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo_hist), &it)) {
    do {
      gchar *u = NULL;
      gtk_tree_model_get(GTK_TREE_MODEL(modelo_hist), &it, COL_URI, &u, -1);
      gboolean igual = g_strcmp0(u, uri) == 0;
      g_free(u);
      if (igual) {
        gtk_list_store_remove(modelo_hist, &it);
        break;
      }
    } while (gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo_hist), &it));
  }

  gchar *base = g_path_get_basename(uri);
  gchar *minus = g_ascii_strdown(titulo ? titulo : base, -1);
  GtkTreeIter nuevo;
  gtk_list_store_prepend(modelo_hist, &nuevo);
  gtk_list_store_set(modelo_hist, &nuevo, COL_TITULO, titulo ? titulo : base,
                     COL_URI, uri, COL_BUSQUEDA, minus, -1);
  g_free(base);
  g_free(minus);

  while (gtk_tree_model_iter_n_children(GTK_TREE_MODEL(modelo_hist), NULL) > 100) {
    gint n = gtk_tree_model_iter_n_children(GTK_TREE_MODEL(modelo_hist), NULL);
    GtkTreePath *p = gtk_tree_path_new_from_indices(n - 1, -1);
    GtkTreeIter ultimo;
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo_hist), &ultimo, p))
      gtk_list_store_remove(modelo_hist, &ultimo);
    gtk_tree_path_free(p);
  }
  historial_guardar();
}

static void historial_cargar(void)
{
  if (modelo_hist)
    return;
  modelo_hist = gtk_list_store_new(N_COLUMNAS, G_TYPE_STRING, G_TYPE_STRING,
                                   G_TYPE_STRING);
  gchar *dir = carpeta_datos();
  gchar *ruta = g_build_filename(dir, "historial.txt", NULL);
  gchar *txt = NULL;
  if (g_file_get_contents(ruta, &txt, NULL, NULL)) {
    gchar **lineas = g_strsplit(txt, "\n", -1);
    for (int i = 0; lineas[i]; i++) {
      if (!*lineas[i])
        continue;
      gchar **p = g_strsplit(lineas[i], "\t", 2);
      if (p[0] && p[1]) {
        GtkTreeIter it;
        gtk_list_store_append(modelo_hist, &it);
        gtk_list_store_set(modelo_hist, &it, COL_TITULO, p[1], COL_URI, p[0],
                           COL_BUSQUEDA, "", -1);
      }
      g_strfreev(p);
    }
    g_strfreev(lineas);
    g_free(txt);
  }
  g_free(ruta);
  g_free(dir);
}

static void cb_hist_activar(GtkTreeView *v, GtkTreePath *camino,
                            GtkTreeViewColumn *col, gpointer datos)
{
  (void)v;
  (void)col;
  (void)datos;
  GtkTreeIter it;
  if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo_hist), &it, camino)) {
    gchar *uri = NULL, *titulo = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(modelo_hist), &it, COL_URI, &uri,
                       COL_TITULO, &titulo, -1);
    if (uri) {
      gchar *archivo = g_filename_from_uri(uri, NULL, NULL);
      if (archivo) {
        agregar_ruta(archivo);
        reproducir_uri(uri, titulo);
      }
      g_free(archivo);
    }
    g_free(uri);
    g_free(titulo);
  }
}

static void cb_hist_agregar(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  gboolean era_vacia = lista_vacia();
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista_hist));
  GList *filas = gtk_tree_selection_get_selected_rows(sel, NULL);
  for (GList *l = filas; l; l = l->next) {
    GtkTreeIter it;
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo_hist), &it, (GtkTreePath *)l->data)) {
      gchar *uri = NULL;
      gtk_tree_model_get(GTK_TREE_MODEL(modelo_hist), &it, COL_URI, &uri, -1);
      gchar *archivo = uri ? g_filename_from_uri(uri, NULL, NULL) : NULL;
      if (archivo)
        agregar_ruta(archivo);
      g_free(archivo);
      g_free(uri);
    }
    gtk_tree_path_free((GtkTreePath *)l->data);
  }
  g_list_free(filas);
  if (era_vacia && !lista_vacia()) {
    GtkTreeIter primera;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
      reproducir_fila(&primera);
  }
}

static void cb_historial(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  if (ventana_hist) {
    gtk_widget_show_all(ventana_hist);
    gtk_window_present(GTK_WINDOW(ventana_hist));
    return;
  }

  historial_cargar();
  ventana_hist = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(ventana_hist), "Historial");
  gtk_window_set_default_size(GTK_WINDOW(ventana_hist), 420, 320);
  gtk_container_set_border_width(GTK_CONTAINER(ventana_hist), 8);

  GtkWidget *caja = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_container_add(GTK_CONTAINER(ventana_hist), caja);

  vista_hist = gtk_tree_view_new_with_model(GTK_TREE_MODEL(modelo_hist));
  gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(vista_hist), FALSE);
  GtkCellRenderer *r = gtk_cell_renderer_text_new();
  gtk_tree_view_append_column(GTK_TREE_VIEW(vista_hist),
      gtk_tree_view_column_new_with_attributes("Título", r, "text", COL_TITULO, NULL));
  g_signal_connect(vista_hist, "row-activated", G_CALLBACK(cb_hist_activar), NULL);

  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                 GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(scroll), vista_hist);
  gtk_box_pack_start(GTK_BOX(caja), scroll, TRUE, TRUE, 0);

  GtkWidget *b = gtk_button_new_with_label("Añadir a la lista");
  g_signal_connect(b, "clicked", G_CALLBACK(cb_hist_agregar), NULL);
  gtk_box_pack_start(GTK_BOX(caja), b, FALSE, FALSE, 0);

  gtk_widget_show_all(ventana_hist);
}

/* ---------------- Marcadores (plugin ml_bookmarks) ---------------- */
typedef struct {
  gint64 ns;
  gchar *uri;
  gchar *titulo;
} Marca;

enum { MARCA_TEXTO, MARCA_URI, MARCA_NS, N_COL_MARCA };

static GPtrArray *marcas = NULL;
static GtkWidget *ventana_marcas = NULL;
static GtkListStore *modelo_marcas = NULL;
static GtkWidget *vista_marcas = NULL;

static void marca_liberar(gpointer p)
{
  Marca *m = p;
  g_free(m->uri);
  g_free(m->titulo);
  g_free(m);
}

static gchar *marcas_ruta(void)
{
  gchar *dir = carpeta_datos();
  gchar *ruta = g_build_filename(dir, "marcadores.txt", NULL);
  g_free(dir);
  return ruta;
}

static void marcas_guardar(void)
{
  GString *s = g_string_new(NULL);
  for (guint i = 0; marcas && i < marcas->len; i++) {
    Marca *m = g_ptr_array_index(marcas, i);
    g_string_append_printf(s, "%" G_GINT64_FORMAT "\t%s\t%s\n",
                           m->ns, m->uri, m->titulo ? m->titulo : "");
  }
  gchar *ruta = marcas_ruta();
  g_file_set_contents(ruta, s->str, (gssize)s->len, NULL);
  g_free(ruta);
  g_string_free(s, TRUE);
}

static void marcas_cargar(void)
{
  if (marcas)
    return;
  marcas = g_ptr_array_new_with_free_func(marca_liberar);
  gchar *ruta = marcas_ruta();
  gchar *txt = NULL;
  if (g_file_get_contents(ruta, &txt, NULL, NULL)) {
    gchar **lineas = g_strsplit(txt, "\n", -1);
    for (int i = 0; lineas[i]; i++) {
      if (!*lineas[i])
        continue;
      gchar **p = g_strsplit(lineas[i], "\t", 3);
      if (p[0] && p[1]) {
        Marca *m = g_new0(Marca, 1);
        m->ns = g_ascii_strtoll(p[0], NULL, 10);
        m->uri = g_strdup(p[1]);
        m->titulo = g_strdup(p[2] ? p[2] : "");
        g_ptr_array_add(marcas, m);
      }
      g_strfreev(p);
    }
    g_strfreev(lineas);
    g_free(txt);
  }
  g_free(ruta);
}

static void marcas_refrescar(void)
{
  if (!modelo_marcas)
    return;
  gtk_list_store_clear(modelo_marcas);
  for (guint i = 0; marcas && i < marcas->len; i++) {
    Marca *m = g_ptr_array_index(marcas, i);
    gchar *t = formatear_tiempo(m->ns);
    gchar *texto = g_strdup_printf("%s  -  %s", t, m->titulo);
    GtkTreeIter it;
    gtk_list_store_append(modelo_marcas, &it);
    gtk_list_store_set(modelo_marcas, &it, MARCA_TEXTO, texto,
                       MARCA_URI, m->uri, MARCA_NS, m->ns, -1);
    g_free(texto);
    g_free(t);
  }
}

static void cb_marcar(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  if (!uri_actual) {
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "Primero reproduce una canción.");
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    return;
  }
  marcas_cargar();
  Marca *m = g_new0(Marca, 1);
  m->ns = posicion_ns;
  m->uri = g_strdup(uri_actual);
  m->titulo = g_strdup(titulo_actual ? titulo_actual : uri_actual);
  g_ptr_array_add(marcas, m);
  marcas_guardar();
  marcas_refrescar();
}

static void cb_marcas_activar(GtkTreeView *v, GtkTreePath *camino,
                              GtkTreeViewColumn *col, gpointer datos)
{
  (void)v;
  (void)col;
  (void)datos;
  GtkTreeIter it;
  if (!gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo_marcas), &it, camino))
    return;
  gchar *uri = NULL;
  gint64 ns = 0;
  gtk_tree_model_get(GTK_TREE_MODEL(modelo_marcas), &it, MARCA_URI, &uri,
                     MARCA_NS, &ns, -1);
  if (!uri) {
    g_free(uri);
    return;
  }
  if (uri_actual && g_strcmp0(uri, uri_actual) == 0) {
    seek_pendiente_ns = ns;
  } else {
    gchar *base = g_path_get_basename(uri);
    reproducir_uri(uri, base);
    seek_pendiente_ns = ns;
    g_free(base);
  }
  g_free(uri);
}

static void cb_marcas_quitar(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista_marcas));
  GtkTreeIter it;
  if (!gtk_tree_selection_get_selected(sel, NULL, &it))
    return;
  gint64 ns = 0;
  gchar *uri = NULL;
  gtk_tree_model_get(GTK_TREE_MODEL(modelo_marcas), &it, MARCA_URI, &uri,
                     MARCA_NS, &ns, -1);
  for (guint i = 0; marcas && i < marcas->len; i++) {
    Marca *m = g_ptr_array_index(marcas, i);
    if (m->ns == ns && g_strcmp0(m->uri, uri) == 0) {
      g_ptr_array_remove_index(marcas, i);
      break;
    }
  }
  g_free(uri);
  marcas_guardar();
  marcas_refrescar();
}

static void cb_marcas(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  if (ventana_marcas) {
    gtk_widget_show_all(ventana_marcas);
    gtk_window_present(GTK_WINDOW(ventana_marcas));
    return;
  }

  marcas_cargar();
  ventana_marcas = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(ventana_marcas), "Marcadores");
  gtk_window_set_default_size(GTK_WINDOW(ventana_marcas), 420, 300);
  gtk_container_set_border_width(GTK_CONTAINER(ventana_marcas), 8);

  GtkWidget *caja = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_container_add(GTK_CONTAINER(ventana_marcas), caja);

  modelo_marcas = gtk_list_store_new(N_COL_MARCA, G_TYPE_STRING, G_TYPE_STRING,
                                     G_TYPE_INT64);
  vista_marcas = gtk_tree_view_new_with_model(GTK_TREE_MODEL(modelo_marcas));
  gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(vista_marcas), FALSE);
  GtkCellRenderer *r = gtk_cell_renderer_text_new();
  gtk_tree_view_append_column(GTK_TREE_VIEW(vista_marcas),
      gtk_tree_view_column_new_with_attributes("Marca", r, "text", MARCA_TEXTO, NULL));
  g_signal_connect(vista_marcas, "row-activated", G_CALLBACK(cb_marcas_activar), NULL);

  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                 GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(scroll), vista_marcas);
  gtk_box_pack_start(GTK_BOX(caja), scroll, TRUE, TRUE, 0);

  GtkWidget *fila = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *b_marcar = gtk_button_new_with_label("Marcar la posición actual");
  GtkWidget *b_quitar = gtk_button_new_with_label("Quitar");
  gtk_box_pack_start(GTK_BOX(fila), b_marcar, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila), b_quitar, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(caja), fila, FALSE, FALSE, 0);
  g_signal_connect(b_marcar, "clicked", G_CALLBACK(cb_marcar), NULL);
  g_signal_connect(b_quitar, "clicked", G_CALLBACK(cb_marcas_quitar), NULL);

  marcas_refrescar();
  gtk_widget_show_all(ventana_marcas);
}

/* ---------------- Bandeja del sistema (plugin gen_tray) ---------------- */
static GtkStatusIcon *icono_bandeja = NULL;
static gboolean saliendo = FALSE;

static void cb_salir(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  saliendo = TRUE;
  srv_detener();
  gtk_main_quit();
}

static void cb_mostrar_ventana(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  gtk_widget_show(ventana);
  gtk_window_present(GTK_WINDOW(ventana));
}

static void cb_tray_menu(GtkStatusIcon *icono, guint boton, guint tiempo, gpointer datos)
{
  (void)datos;
  GtkWidget *m = gtk_menu_new();
  GtkWidget *i_mostrar = gtk_menu_item_new_with_label("Mostrar");
  GtkWidget *i_play = gtk_menu_item_new_with_label("Reproducir / Pausa");
  GtkWidget *i_next = gtk_menu_item_new_with_label("Siguiente");
  GtkWidget *i_prev = gtk_menu_item_new_with_label("Anterior");
  GtkWidget *i_eq = gtk_menu_item_new_with_label("Ecualizador");
  GtkWidget *i_sep = gtk_separator_menu_item_new();
  GtkWidget *i_salir = gtk_menu_item_new_with_label("Salir");

  g_signal_connect(i_mostrar, "activate", G_CALLBACK(cb_mostrar_ventana), NULL);
  g_signal_connect(i_play, "activate", G_CALLBACK(cb_play_pausa), NULL);
  g_signal_connect(i_next, "activate", G_CALLBACK(cb_siguiente), NULL);
  g_signal_connect(i_prev, "activate", G_CALLBACK(cb_anterior), NULL);
  g_signal_connect(i_eq, "activate", G_CALLBACK(cb_mostrar_eq), NULL);
  g_signal_connect(i_salir, "activate", G_CALLBACK(cb_salir), NULL);

  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_mostrar);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_sep);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_play);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_next);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_prev);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_eq);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_sep);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_salir);
  gtk_widget_show_all(m);
  gtk_menu_popup(GTK_MENU(m), NULL, NULL, gtk_status_icon_position_menu,
                 icono, boton, tiempo);
}

/* Cerrar la ventana la esconde en la bandeja si hay bandeja de verdad */
static gboolean cb_cerrar_ventana(GtkWidget *w, GdkEvent *ev, gpointer datos)
{
  (void)w;
  (void)ev;
  (void)datos;
  if (!saliendo && icono_bandeja && gtk_status_icon_is_embedded(icono_bandeja)) {
    gtk_widget_hide(ventana);
    return TRUE;
  }
  return FALSE;
}

static void crear_bandeja(void)
{
  icono_bandeja = gtk_status_icon_new_from_icon_name("audio-x-generic");
  gtk_status_icon_set_tooltip_text(icono_bandeja, "Reproductor de ARIA");
  g_signal_connect(icono_bandeja, "popup-menu", G_CALLBACK(cb_tray_menu), NULL);
  g_signal_connect(icono_bandeja, "activate", G_CALLBACK(cb_mostrar_ventana), NULL);
  gtk_status_icon_set_visible(icono_bandeja, TRUE);
  g_signal_connect(ventana, "delete-event", G_CALLBACK(cb_cerrar_ventana), NULL);
}

/* ---------------- Listas .m3u (formato de Aria Player) ---------------- */
static void guardar_lista(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Guardar lista", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_SAVE,
      "Cancelar", GTK_RESPONSE_CANCEL, "Guardar", GTK_RESPONSE_ACCEPT, NULL);
  gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), "lista.m3u");
  gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);

  GtkFileFilter *f = gtk_file_filter_new();
  gtk_file_filter_set_name(f, "Listas (.m3u, .pls)");
  gtk_file_filter_add_pattern(f, "*.m3u");
  gtk_file_filter_add_pattern(f, "*.M3U");
  gtk_file_filter_add_pattern(f, "*.pls");
  gtk_file_filter_add_pattern(f, "*.PLS");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), f);
  gchar *ldir = ml_listas_dir();
  gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), ldir);
  g_free(ldir);

  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *ruta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    gboolean pls = g_str_has_suffix(ruta, ".pls") || g_str_has_suffix(ruta, ".PLS");
    GString *txt = g_string_new(pls ? "[playlist]\n" : "#EXTM3U\n");
    int numero = 0;
    GtkTreeIter it;
    gboolean hay = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo), &it);
    while (hay) {
      gchar *uri = NULL;
      gtk_tree_model_get(GTK_TREE_MODEL(modelo), &it, COL_URI, &uri, -1);
      gchar *archivo = uri ? g_filename_from_uri(uri, NULL, NULL) : NULL;
      if (archivo) {
        if (pls) {
          gchar *base = g_path_get_basename(archivo);
          numero++;
          g_string_append_printf(txt, "File%d=%s\nTitle%d=%s\nLength%d=-1\n",
                                 numero, archivo, numero, base, numero);
          g_free(base);
        } else {
          g_string_append_printf(txt, "%s\n", archivo);
        }
      }
      g_free(archivo);
      g_free(uri);
      hay = gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo), &it);
    }
    if (pls)
      g_string_append_printf(txt, "NumberOfEntries=%d\nVersion=2\n", numero);
    GError *error = NULL;
    if (!g_file_set_contents(ruta, txt->str, (gssize)txt->len, &error)) {
      GtkWidget *av = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
          GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "No pude guardar la lista: %s",
          error ? error->message : "motivo desconocido");
      gtk_dialog_run(GTK_DIALOG(av));
      gtk_widget_destroy(av);
      g_clear_error(&error);
    }
    g_string_free(txt, TRUE);
    g_free(ruta);
  }
  gtk_widget_destroy(d);
}

static void cargar_lista_archivo(const char *ruta)
{
  if (!ruta || !*ruta)
    return;
  gchar *contenido = NULL;
  gsize largo = 0;
  gboolean era_vacia = lista_vacia();
  if (g_file_get_contents(ruta, &contenido, &largo, NULL)) {
    gchar **lineas = g_strsplit(contenido, "\n", -1);
    gchar *carpeta = g_path_get_dirname(ruta);
    for (int i = 0; lineas[i]; i++) {
      gchar *l = g_strstrip(lineas[i]);
      if (!*l || *l == '#')
        continue;
      if (g_ascii_strncasecmp(l, "File", 4) == 0) {
        gchar *igual = strchr(l, '=');
        if (!igual)
          continue;
        l = g_strstrip(igual + 1);
      }
      if (g_path_is_absolute(l))
        agregar_ruta(l);
      else if (strstr(l, "://"))
        agregar_url(l, l, FALSE);
      else {
        gchar *completa = g_build_filename(carpeta, l, NULL);
        agregar_ruta(completa);
        g_free(completa);
      }
    }
    g_free(carpeta);
    g_strfreev(lineas);
    g_free(contenido);
  }
  if (era_vacia && !lista_vacia()) {
    GtkTreeIter primera;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
      reproducir_fila(&primera);
  }
}

static void abrir_lista(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Abrir lista", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_OPEN,
      "Cancelar", GTK_RESPONSE_CANCEL, "Abrir", GTK_RESPONSE_ACCEPT, NULL);
  GtkFileFilter *f = gtk_file_filter_new();
  gtk_file_filter_set_name(f, "Listas (.m3u, .pls)");
  gtk_file_filter_add_pattern(f, "*.m3u");
  gtk_file_filter_add_pattern(f, "*.M3U");
  gtk_file_filter_add_pattern(f, "*.pls");
  gtk_file_filter_add_pattern(f, "*.PLS");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), f);

  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *ruta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    cargar_lista_archivo(ruta);
    g_free(ruta);
  }
  gtk_widget_destroy(d);
}

/* ---------------- Media Library (ml_*) ---------------- */
enum { ML_TEXTO, ML_URI, ML_EXTRA, N_COL_ML };

static GtkWidget *ventana_ml = NULL;
static GtkListStore *modelo_ml = NULL;
static GtkWidget *vista_ml = NULL;
static GtkWidget *ml_cabecera = NULL;
static GtkWidget *ml_b_play = NULL, *ml_b_add = NULL, *ml_b_scan = NULL;
static GtkWidget *ml_b_radio_add = NULL, *ml_b_radio_del = NULL, *ml_b_refresh = NULL;
static int ml_seccion = 0;

static const char *ML_SECCIONES[] = {
  "Biblioteca local", "Historial", "Marcadores", "Listas de reproducción",
  "Radio online", "Dispositivos", NULL
};

static gchar *ml_archivo_datos(const char *nombre)
{
  gchar *dir = carpeta_datos();
  gchar *ruta = g_build_filename(dir, nombre, NULL);
  g_free(dir);
  return ruta;
}

static gchar *ml_listas_dir(void)
{
  gchar *dir = carpeta_datos();
  gchar *sub = g_build_filename(dir, "listas", NULL);
  g_mkdir_with_parents(sub, 0700);
  g_free(dir);
  return sub;
}

static void ml_anadir(const char *texto, const char *uri, const char *extra)
{
  if (!modelo_ml)
    return;
  GtkTreeIter it;
  gtk_list_store_append(modelo_ml, &it);
  gtk_list_store_set(modelo_ml, &it, ML_TEXTO, texto ? texto : "",
                     ML_URI, uri ? uri : "", ML_EXTRA, extra ? extra : "", -1);
}

static gchar *ml_nombre_audio(const char *ruta)
{
  Etiquetas *et = leer_etiquetas(ruta);
  gchar *base = g_path_get_basename(ruta);
  gchar *res = NULL;
  if (et && et->titulo && *et->titulo) {
    if (et->artista && *et->artista)
      res = g_strdup_printf("%s - %s", et->artista, et->titulo);
    else
      res = g_strdup(et->titulo);
  } else {
    res = g_strdup(base);
  }
  etiquetas_liberar(et);
  g_free(base);
  return res;
}

static void ml_bib_cargar(void)
{
  gchar *ruta = ml_archivo_datos("biblioteca.txt");
  gchar *txt = NULL;
  if (g_file_get_contents(ruta, &txt, NULL, NULL)) {
    gchar **lineas = g_strsplit(txt, "\n", -1);
    for (int i = 0; lineas[i]; i++) {
      gchar *l = g_strstrip(lineas[i]);
      if (!*l)
        continue;
      gchar *tab = strchr(l, '\t');
      if (tab) {
        *tab = '\0';
        ml_anadir(tab + 1, l, "file");
      } else {
        ml_anadir(l, l, "file");
      }
    }
    g_strfreev(lineas);
    g_free(txt);
  }
  if (gtk_tree_model_iter_n_children(GTK_TREE_MODEL(modelo_ml), NULL) == 0)
    ml_anadir("(Vacía: pulsa «Escanear carpeta...» para añadir música)", "", "");
  g_free(ruta);
}

static void ml_hist_refrescar(void)
{
  gchar *ruta = ml_archivo_datos("historial.txt");
  gchar *txt = NULL;
  if (g_file_get_contents(ruta, &txt, NULL, NULL)) {
    gchar **lineas = g_strsplit(txt, "\n", -1);
    for (int i = 0; lineas[i]; i++) {
      gchar *l = g_strstrip(lineas[i]);
      if (!*l)
        continue;
      gchar *tab = strchr(l, '\t');
      if (tab) {
        *tab = '\0';
        ml_anadir(tab + 1, l, "file");
      } else {
        ml_anadir(l, l, "file");
      }
    }
    g_strfreev(lineas);
    g_free(txt);
  }
  if (gtk_tree_model_iter_n_children(GTK_TREE_MODEL(modelo_ml), NULL) == 0)
    ml_anadir("(Todavía no has reproducido nada)", "", "");
  g_free(ruta);
}

static void ml_marcas_refrescar(void)
{
  marcas_cargar();
  for (guint i = 0; marcas && i < marcas->len; i++) {
    Marca *m = g_ptr_array_index(marcas, i);
    gint64 seg = m->ns / GST_SECOND;
    gchar *texto = g_strdup_printf("%s - %s  [%" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT "]",
                                   m->titulo ? m->titulo : "Pista",
                                   g_path_get_basename(m->uri ? m->uri : ""),
                                   seg / 60, seg % 60);
    gchar *extra = g_strdup_printf("%" G_GINT64_FORMAT, m->ns);
    ml_anadir(texto, m->uri, extra);
    g_free(extra);
    g_free(texto);
  }
  if (gtk_tree_model_iter_n_children(GTK_TREE_MODEL(modelo_ml), NULL) == 0)
    ml_anadir("(Sin marcadores: usa «Marcar esta posición»)", "", "");
}

static void ml_listas_refrescar(void)
{
  gchar *dir = ml_listas_dir();
  GDir *d = g_dir_open(dir, 0, NULL);
  int n = 0;
  if (d) {
    const gchar *nombre;
    while ((nombre = g_dir_read_name(d)) != NULL) {
      if (!g_str_has_suffix(nombre, ".m3u") && !g_str_has_suffix(nombre, ".M3U") &&
          !g_str_has_suffix(nombre, ".pls") && !g_str_has_suffix(nombre, ".PLS"))
        continue;
      gchar *ruta = g_build_filename(dir, nombre, NULL);
      ml_anadir(nombre, ruta, "lista");
      g_free(ruta);
      n++;
    }
    g_dir_close(d);
  }
  if (n == 0)
    ml_anadir("(Guarda una lista y aparecerá aquí)", "", "");
  g_free(dir);
}

static void ml_radio_refrescar(void)
{
  gchar *ruta = ml_archivo_datos("radio.txt");
  if (!g_file_test(ruta, G_FILE_TEST_EXISTS)) {
    g_file_set_contents(ruta,
      "https://icecast.radiofrance.fr/fip-hifi.aac\tFIP (Radio France)\n"
      "https://icecast.radiofrance.fr/franceinter-hifi.aac\tFrance Inter\n"
      "https://ice5.somafm.com/groovesalad-128-mp3\tSomaFM Groove Salad\n"
      "https://stream.radioparadise.com/aac-128\tRadio Paradise\n", -1, NULL);
  }
  gchar *txt = NULL;
  if (g_file_get_contents(ruta, &txt, NULL, NULL)) {
    gchar **lineas = g_strsplit(txt, "\n", -1);
    for (int i = 0; lineas[i]; i++) {
      gchar *l = g_strstrip(lineas[i]);
      if (!*l || *l == '#')
        continue;
      gchar *tab = strchr(l, '\t');
      if (tab) {
        *tab = '\0';
        ml_anadir(tab + 1, l, "radio");
      } else {
        ml_anadir(l, l, "radio");
      }
    }
    g_strfreev(lineas);
    g_free(txt);
  }
  if (gtk_tree_model_iter_n_children(GTK_TREE_MODEL(modelo_ml), NULL) == 0)
    ml_anadir("(Sin emisoras: pulsa «Añadir emisora...»)", "", "");
  g_free(ruta);
}

static gboolean ml_fs_extraible(const char *tipo)
{
  static const char *tipos[] = {"vfat", "exfat", "ntfs", "ntfs3", "fuseblk",
                                "hfsplus", "iso9660", "udf", NULL};
  for (int i = 0; tipos[i]; i++)
    if (g_strcmp0(tipo, tipos[i]) == 0)
      return TRUE;
  return FALSE;
}

static void ml_dispositivos_refrescar(void)
{
  FILE *f = fopen("/proc/mounts", "r");
  int n = 0;
  if (f) {
    char linea[1024];
    while (fgets(linea, sizeof(linea), f)) {
      char disp[256], punto[512], tipo[64];
      if (sscanf(linea, "%255s %511s %63s", disp, punto, tipo) != 3)
        continue;
      if (!ml_fs_extraible(tipo))
        continue;
      if (g_str_has_prefix(punto, "/boot") || !g_file_test(punto, G_FILE_TEST_IS_DIR))
        continue;
      GPtrArray *rutas = g_ptr_array_new_with_free_func(g_free);
      bib_escanear(punto, 2, rutas);
      for (guint i = 0; i < rutas->len && i < 200; i++) {
        const char *r = g_ptr_array_index(rutas, i);
        gchar *uri = g_filename_to_uri(r, NULL, NULL);
        gchar *tit = ml_nombre_audio(r);
        ml_anadir(tit, uri, "file");
        g_free(uri);
        g_free(tit);
        n++;
      }
      g_ptr_array_free(rutas, TRUE);
    }
    fclose(f);
  }
  if (n == 0)
    ml_anadir("(No hay dispositivos extraíbles montados)", "", "");
}

static void ml_cargar_seccion(int sec)
{
  ml_seccion = sec;
  gtk_list_store_clear(modelo_ml);
  switch (sec) {
    case 0: ml_bib_cargar(); break;
    case 1: ml_hist_refrescar(); break;
    case 2: ml_marcas_refrescar(); break;
    case 3: ml_listas_refrescar(); break;
    case 4: ml_radio_refrescar(); break;
    default: ml_dispositivos_refrescar(); break;
  }
  gtk_label_set_text(GTK_LABEL(ml_cabecera), ML_SECCIONES[sec]);
  gtk_widget_set_visible(ml_b_scan, sec == 0);
  gtk_widget_set_visible(ml_b_radio_add, sec == 4);
  gtk_widget_set_visible(ml_b_radio_del, sec == 4);
  gtk_widget_set_visible(ml_b_refresh, sec == 5);
  gtk_widget_set_visible(ml_b_play, sec != 3);
  gtk_widget_set_visible(ml_b_add, sec != 3);
}

static void cb_ml_escanear(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Escanear una carpeta", GTK_WINDOW(ventana_ml), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
      "Cancelar", GTK_RESPONSE_CANCEL, "Escanear", GTK_RESPONSE_ACCEPT, NULL);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *carpeta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    GPtrArray *rutas = g_ptr_array_new_with_free_func(g_free);
    bib_escanear(carpeta, 4, rutas);
    g_ptr_array_sort(rutas, (GCompareFunc)g_strcmp0);
    GString *txt = g_string_new(NULL);
    for (guint i = 0; i < rutas->len; i++) {
      const char *r = g_ptr_array_index(rutas, i);
      gchar *uri = g_filename_to_uri(r, NULL, NULL);
      gchar *tit = ml_nombre_audio(r);
      if (uri) {
        g_string_append_printf(txt, "%s\t%s\n", uri, tit);
        g_free(uri);
      }
      g_free(tit);
    }
    if (rutas->len > 0) {
      gchar *archivo = ml_archivo_datos("biblioteca.txt");
      g_file_set_contents(archivo, txt->str, (gssize)txt->len, NULL);
      g_free(archivo);
    } else {
      aviso("No encontré archivos de audio en esa carpeta.");
    }
    g_string_free(txt, TRUE);
    g_ptr_array_free(rutas, TRUE);
    g_free(carpeta);
    ml_cargar_seccion(0);
  }
  gtk_widget_destroy(d);
}

static void cb_ml_radio_add(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *d = gtk_dialog_new_with_buttons("Añadir emisora", GTK_WINDOW(ventana_ml),
      GTK_DIALOG_MODAL, "Cancelar", GTK_RESPONSE_CANCEL,
      "Añadir", GTK_RESPONSE_ACCEPT, NULL);
  gtk_container_set_border_width(GTK_CONTAINER(d), 10);
  GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(d));
  GtkWidget *g = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(g), 6);
  gtk_grid_set_column_spacing(GTK_GRID(g), 8);
  GtkWidget *e_nombre = gtk_entry_new();
  GtkWidget *e_url = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(e_nombre), "Nombre de la emisora");
  gtk_entry_set_placeholder_text(GTK_ENTRY(e_url), "https://...");
  gtk_entry_set_width_chars(GTK_ENTRY(e_url), 34);
  gtk_grid_attach(GTK_GRID(g), gtk_label_new("Nombre"), 0, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(g), e_nombre, 1, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(g), gtk_label_new("URL"), 0, 1, 1, 1);
  gtk_grid_attach(GTK_GRID(g), e_url, 1, 1, 1, 1);
  gtk_box_pack_start(GTK_BOX(area), g, TRUE, TRUE, 0);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *url = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(e_url))));
    gchar *nom = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(e_nombre))));
    if (*url) {
      gchar *ruta = ml_archivo_datos("radio.txt");
      FILE *f = fopen(ruta, "a");
      if (f) {
        fprintf(f, "%s\t%s\n", url, *nom ? nom : url);
        fclose(f);
      }
      g_free(ruta);
    }
    g_free(url);
    g_free(nom);
    ml_cargar_seccion(4);
  }
  gtk_widget_destroy(d);
}

static void cb_ml_radio_del(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista_ml));
  GtkTreeIter it;
  if (!gtk_tree_selection_get_selected(sel, NULL, &it))
    return;
  gchar *uri = NULL;
  gtk_tree_model_get(GTK_TREE_MODEL(modelo_ml), &it, ML_URI, &uri, -1);
  if (!uri || !*uri) {
    g_free(uri);
    return;
  }
  gchar *ruta = ml_archivo_datos("radio.txt");
  gchar *txt = NULL;
  if (g_file_get_contents(ruta, &txt, NULL, NULL)) {
    GString *out = g_string_new(NULL);
    gchar **lineas = g_strsplit(txt, "\n", -1);
    for (int i = 0; lineas[i]; i++) {
      gchar *l = g_strstrip(lineas[i]);
      if (!*l)
        continue;
      gchar *tab = strchr(l, '\t');
      gchar *u = tab ? g_strndup(l, (gsize)(tab - l)) : g_strdup(l);
      if (g_strcmp0(u, uri) != 0)
        g_string_append_printf(out, "%s\n", l);
      g_free(u);
    }
    g_strfreev(lineas);
    g_free(txt);
    g_file_set_contents(ruta, out->str, (gssize)out->len, NULL);
    g_string_free(out, TRUE);
  }
  g_free(ruta);
  g_free(uri);
  ml_cargar_seccion(4);
}

static void cb_ml_refrescar(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  ml_cargar_seccion(ml_seccion);
}

static void cb_ml_seccion(GtkListBox *lb, GtkListBoxRow *row, gpointer datos)
{
  (void)lb; (void)datos;
  int idx = gtk_list_box_row_get_index(row);
  if (idx >= 0 && idx <= 5)
    ml_cargar_seccion(idx);
}

static void ml_activar_iter(GtkTreeIter *it)
{
  gchar *texto = NULL, *uri = NULL, *extra = NULL;
  gtk_tree_model_get(GTK_TREE_MODEL(modelo_ml), it, ML_TEXTO, &texto,
                     ML_URI, &uri, ML_EXTRA, &extra, -1);
  if (uri && *uri) {
    if (ml_seccion == 3) {
      cargar_lista_archivo(uri);
    } else if (ml_seccion == 2) {
      reproducir_uri(uri, texto);
      gint64 ns = g_ascii_strtoll(extra ? extra : "0", NULL, 10);
      if (ns > 0)
        seek_pendiente_ns = ns;
    } else {
      reproducir_uri(uri, texto);
    }
  }
  g_free(texto);
  g_free(uri);
  g_free(extra);
}

static void cb_ml_activar(GtkTreeView *v, GtkTreePath *camino,
                          GtkTreeViewColumn *col, gpointer datos)
{
  (void)v; (void)col; (void)datos;
  GtkTreeIter it;
  if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo_ml), &it, camino))
    ml_activar_iter(&it);
}

static void cb_ml_play(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista_ml));
  GtkTreeIter it;
  if (gtk_tree_selection_get_selected(sel, NULL, &it))
    ml_activar_iter(&it);
}

static void cb_ml_add(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  gboolean era_vacia = lista_vacia();
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista_ml));
  GList *filas = gtk_tree_selection_get_selected_rows(sel, NULL);
  if (!filas) {
    GtkTreeIter it;
    gboolean hay = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo_ml), &it);
    while (hay) {
      gchar *texto = NULL, *uri = NULL;
      gtk_tree_model_get(GTK_TREE_MODEL(modelo_ml), &it, ML_TEXTO, &texto, ML_URI, &uri, -1);
      if (uri && *uri) {
        if (ml_seccion == 3) {
          cargar_lista_archivo(uri);
        } else if (ml_seccion == 4 || g_str_has_prefix(uri, "http://") || g_str_has_prefix(uri, "https://")) {
          agregar_url(uri, texto, FALSE);
        } else if (g_str_has_prefix(uri, "file://")) {
          gchar *archivo = g_filename_from_uri(uri, NULL, NULL);
          if (archivo) {
            agregar_ruta(archivo);
            g_free(archivo);
          }
        }
      }
      g_free(texto);
      g_free(uri);
      hay = gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo_ml), &it);
    }
  } else {
    for (GList *l = filas; l; l = l->next) {
      GtkTreeIter it;
      if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo_ml), &it, (GtkTreePath *)l->data)) {
        gchar *texto = NULL, *uri = NULL;
        gtk_tree_model_get(GTK_TREE_MODEL(modelo_ml), &it, ML_TEXTO, &texto, ML_URI, &uri, -1);
        if (uri && *uri) {
          if (ml_seccion == 3) {
            cargar_lista_archivo(uri);
          } else if (ml_seccion == 4 || g_str_has_prefix(uri, "http://") || g_str_has_prefix(uri, "https://")) {
            agregar_url(uri, texto, FALSE);
          } else if (g_str_has_prefix(uri, "file://")) {
            gchar *archivo = g_filename_from_uri(uri, NULL, NULL);
            if (archivo) {
              agregar_ruta(archivo);
              g_free(archivo);
            }
          }
        }
        g_free(texto);
        g_free(uri);
      }
      gtk_tree_path_free((GtkTreePath *)l->data);
    }
    g_list_free(filas);
  }
  if (era_vacia && !lista_vacia()) {
    GtkTreeIter primera;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
      reproducir_fila(&primera);
  }
}

static void cb_media_library(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  if (ventana_ml) {
    gtk_widget_show_all(ventana_ml);
    gtk_window_present(GTK_WINDOW(ventana_ml));
    return;
  }
  ventana_ml = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(ventana_ml), "Media Library");
  gtk_window_set_default_size(GTK_WINDOW(ventana_ml), 760, 460);
  g_signal_connect(ventana_ml, "delete-event", G_CALLBACK(ocultar_al_cerrar), NULL);

  GtkWidget *raiz = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_container_add(GTK_CONTAINER(ventana_ml), raiz);

  GtkWidget *lado = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_size_request(lado, 170, -1);
  GtkWidget *lb = gtk_list_box_new();
  for (int i = 0; ML_SECCIONES[i]; i++) {
    GtkWidget *et = gtk_label_new(ML_SECCIONES[i]);
    gtk_label_set_xalign(GTK_LABEL(et), 0.0);
    gtk_widget_set_margin_start(et, 10);
    gtk_widget_set_margin_end(et, 8);
    gtk_widget_set_margin_top(et, 7);
    gtk_widget_set_margin_bottom(et, 7);
    gtk_list_box_insert(GTK_LIST_BOX(lb), et, -1);
  }
  g_signal_connect(lb, "row-activated", G_CALLBACK(cb_ml_seccion), NULL);
  GtkWidget *scroll_l = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll_l),
                                 GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(scroll_l), lb);
  gtk_box_pack_start(GTK_BOX(lado), scroll_l, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(raiz), lado, FALSE, FALSE, 0);

  GtkWidget *der = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_container_set_border_width(GTK_CONTAINER(der), 8);
  gtk_box_pack_start(GTK_BOX(raiz), der, TRUE, TRUE, 0);

  ml_cabecera = gtk_label_new("Biblioteca local");
  gtk_widget_set_halign(ml_cabecera, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(der), ml_cabecera, FALSE, FALSE, 0);

  GtkWidget *barra = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  ml_b_play = gtk_button_new_with_label("Reproducir");
  ml_b_add = gtk_button_new_with_label("Añadir a la lista");
  ml_b_scan = gtk_button_new_with_label("Escanear carpeta...");
  ml_b_radio_add = gtk_button_new_with_label("Añadir emisora...");
  ml_b_radio_del = gtk_button_new_with_label("Quitar emisora");
  ml_b_refresh = gtk_button_new_with_label("Actualizar");
  gtk_box_pack_start(GTK_BOX(barra), ml_b_play, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(barra), ml_b_add, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(barra), ml_b_scan, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(barra), ml_b_radio_add, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(barra), ml_b_radio_del, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(barra), ml_b_refresh, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(der), barra, FALSE, FALSE, 0);

  modelo_ml = gtk_list_store_new(N_COL_ML, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
  vista_ml = gtk_tree_view_new_with_model(GTK_TREE_MODEL(modelo_ml));
  gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(vista_ml), FALSE);
  GtkCellRenderer *r = gtk_cell_renderer_text_new();
  g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
  gtk_tree_view_append_column(GTK_TREE_VIEW(vista_ml),
      gtk_tree_view_column_new_with_attributes("Elemento", r, "text", ML_TEXTO, NULL));
  g_signal_connect(vista_ml, "row-activated", G_CALLBACK(cb_ml_activar), NULL);
  GtkWidget *scroll_v = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll_v),
                                 GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(scroll_v), vista_ml);
  gtk_box_pack_start(GTK_BOX(der), scroll_v, TRUE, TRUE, 0);

  g_signal_connect(ml_b_play, "clicked", G_CALLBACK(cb_ml_play), NULL);
  g_signal_connect(ml_b_add, "clicked", G_CALLBACK(cb_ml_add), NULL);
  g_signal_connect(ml_b_scan, "clicked", G_CALLBACK(cb_ml_escanear), NULL);
  g_signal_connect(ml_b_radio_add, "clicked", G_CALLBACK(cb_ml_radio_add), NULL);
  g_signal_connect(ml_b_radio_del, "clicked", G_CALLBACK(cb_ml_radio_del), NULL);
  g_signal_connect(ml_b_refresh, "clicked", G_CALLBACK(cb_ml_refrescar), NULL);

  gtk_widget_show_all(ventana_ml);
  GtkListBoxRow *r0 = gtk_list_box_get_row_at_index(GTK_LIST_BOX(lb), 0);
  if (r0)
    gtk_list_box_select_row(GTK_LIST_BOX(lb), r0);
  ml_cargar_seccion(0);
}

/* ---------------- Visualizaciones nativas (sustituto de AVS) ---------------- */
static GtkWidget *ventana_vis = NULL;
static GtkWidget *area_vis = NULL;
static int vis_modo = 0;
static gdouble vis_picos[64];
static guint vis_timer = 0;
static const char *VIS_MODOS[] = {"Barras espejo", "Anillo radial", "Onda", NULL};

static gboolean cb_vis_dibujar(GtkWidget *w, cairo_t *cr, gpointer datos)
{
  (void)w; (void)datos;
  int an = gtk_widget_get_allocated_width(area_vis);
  int al = gtk_widget_get_allocated_height(area_vis);
  if (an <= 0 || al <= 0)
    return FALSE;
  cairo_pattern_t *fondo = cairo_pattern_create_linear(0, 0, 0, al);
  cairo_pattern_add_color_stop_rgb(fondo, 0.0, 0.01, 0.03, 0.06);
  cairo_pattern_add_color_stop_rgb(fondo, 1.0, 0.02, 0.07, 0.11);
  cairo_set_source(cr, fondo);
  cairo_paint(cr);
  cairo_pattern_destroy(fondo);

  int n = n_niveles_espectro > 0 ? n_niveles_espectro : 32;
  if (n > 64)
    n = 64;
  gdouble fase = g_get_monotonic_time() / 1000000.0;
  gdouble vals[64];
  for (int i = 0; i < n; i++) {
    gdouble f;
    if (n_niveles_espectro > 0) {
      f = (niveles_espectro[i] + 70.0) / 70.0;
      if (f < 0) f = 0;
      if (f > 1) f = 1;
    } else {
      f = 0.16 + 0.08 * sin(fase * 1.8 + i * 0.4);
    }
    vals[i] = f;
    if (f > vis_picos[i])
      vis_picos[i] = f;
    else
      vis_picos[i] *= 0.95;
  }

  if (vis_modo == 0) {
    gdouble ancho = (gdouble)an / (gdouble)n;
    gdouble base = (gdouble)al * 0.5;
    for (int i = 0; i < n; i++) {
      gdouble alto = vals[i] * (gdouble)al * 0.40;
      double x = i * ancho + ancho * 0.12;
      double w = ancho * 0.76;
      cairo_pattern_t *p = cairo_pattern_create_linear(0, base - alto, 0, base);
      cairo_pattern_add_color_stop_rgb(p, 0.0, 0.95, 0.85, 0.25);
      cairo_pattern_add_color_stop_rgb(p, 0.45, 0.24, 0.96, 0.55);
      cairo_pattern_add_color_stop_rgb(p, 1.0, 0.15, 0.55, 1.0);
      cairo_set_source(cr, p);
      cairo_rectangle(cr, x, base - alto, w, alto);
      cairo_fill(cr);
      cairo_set_source_rgba(cr, 0.23, 0.75, 0.95, 0.18);
      cairo_rectangle(cr, x, base + 2, w, alto * 0.55);
      cairo_fill(cr);
      cairo_pattern_destroy(p);
      cairo_set_source_rgb(cr, 0.85, 1.0, 0.95);
      cairo_rectangle(cr, x, base - alto - 2.0 - vis_picos[i] * 8.0, w, 2);
      cairo_fill(cr);
    }
    cairo_set_source_rgba(cr, 0.24, 0.96, 0.55, 0.45);
    cairo_rectangle(cr, 0, base - 1, an, 2);
    cairo_fill(cr);
  } else if (vis_modo == 1) {
    gdouble cx = an / 2.0, cy = al / 2.0;
    gdouble m = an < al ? an : al;
    gdouble rmin = m * 0.10, rmax = m * 0.40;
    cairo_set_line_width(cr, 4.0);
    for (int i = 0; i < n; i++) {
      gdouble a = -G_PI / 2.0 + 2.0 * G_PI * i / n + fase * 0.15;
      gdouble r1 = rmin + vals[i] * (rmax - rmin);
      cairo_set_source_rgba(cr, 0.20 + 0.35 * vals[i], 0.85, 0.75 - 0.35 * vals[i], 0.9);
      cairo_move_to(cr, cx + cos(a) * r1, cy + sin(a) * r1);
      cairo_line_to(cr, cx + cos(a) * rmin, cy + sin(a) * rmin);
      cairo_stroke(cr);
    }
    cairo_set_line_width(cr, 1.5);
    cairo_set_source_rgba(cr, 0.24, 0.96, 0.55, 0.35);
    cairo_arc(cr, cx, cy, rmin, 0, 2.0 * G_PI);
    cairo_stroke(cr);
  } else {
    cairo_set_line_width(cr, 2.5);
    cairo_move_to(cr, 0, al / 2.0);
    for (int i = 0; i < n; i++) {
      gdouble x = (gdouble)an * i / (n - 1);
      gdouble amp = vals[i] * al * 0.38;
      gdouble y = al / 2.0 + sin((double)i * 0.55 + fase * 3.0) * amp;
      cairo_line_to(cr, x, y);
    }
    cairo_set_source_rgb(cr, 0.24, 0.96, 0.55);
    cairo_stroke(cr);
    cairo_move_to(cr, 0, al / 2.0);
    for (int i = 0; i < n; i++) {
      gdouble x = (gdouble)an * i / (n - 1);
      gdouble amp = vals[n - 1 - i] * al * 0.28;
      gdouble y = al / 2.0 + sin((double)i * 0.4 - fase * 2.2) * amp;
      cairo_line_to(cr, x, y);
    }
    cairo_set_source_rgba(cr, 0.23, 0.65, 1.0, 0.75);
    cairo_stroke(cr);
  }

  cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size(cr, 13);
  cairo_set_source_rgba(cr, 0.78, 0.96, 0.90, 0.85);
  gchar *txt = g_strdup_printf("AVS · %s   [clic: cambiar modo · F: pantalla completa]", VIS_MODOS[vis_modo]);
  cairo_move_to(cr, 14, al - 14);
  cairo_show_text(cr, txt);
  g_free(txt);
  return TRUE;
}

static gboolean cb_vis_tick(gpointer datos)
{
  (void)datos;
  if (ventana_vis && area_vis && gtk_widget_get_visible(ventana_vis))
    gtk_widget_queue_draw(area_vis);
  return G_SOURCE_CONTINUE;
}

static gboolean cb_vis_click(GtkWidget *w, GdkEventButton *ev, gpointer datos)
{
  (void)w; (void)datos;
  if (ev->button == 1) {
    vis_modo = (vis_modo + 1) % 3;
    gtk_widget_queue_draw(area_vis);
  }
  return TRUE;
}

static gboolean cb_vis_key(GtkWidget *w, GdkEventKey *ev, gpointer datos)
{
  (void)w; (void)datos;
  GdkWindow *gw = gtk_widget_get_window(ventana_vis);
  gboolean pantalla = gw && (gdk_window_get_state(gw) & GDK_WINDOW_STATE_FULLSCREEN);
  if (ev->keyval == GDK_KEY_f || ev->keyval == GDK_KEY_F) {
    if (pantalla)
      gtk_window_unfullscreen(GTK_WINDOW(ventana_vis));
    else
      gtk_window_fullscreen(GTK_WINDOW(ventana_vis));
    return TRUE;
  }
  if (ev->keyval == GDK_KEY_Escape) {
    if (pantalla)
      gtk_window_unfullscreen(GTK_WINDOW(ventana_vis));
    else
      gtk_widget_hide(ventana_vis);
    return TRUE;
  }
  if (ev->keyval == GDK_KEY_space || ev->keyval == GDK_KEY_m || ev->keyval == GDK_KEY_M) {
    vis_modo = (vis_modo + 1) % 3;
    gtk_widget_queue_draw(area_vis);
    return TRUE;
  }
  return FALSE;
}

static void cb_visualizaciones(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  if (!ventana_vis) {
    for (int i = 0; i < 64; i++)
      vis_picos[i] = 0;
    ventana_vis = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(ventana_vis), "Visualizaciones · AVS");
    gtk_window_set_default_size(GTK_WINDOW(ventana_vis), 720, 420);
    g_signal_connect(ventana_vis, "delete-event", G_CALLBACK(ocultar_al_cerrar), NULL);
    g_signal_connect(ventana_vis, "key-press-event", G_CALLBACK(cb_vis_key), NULL);
    area_vis = gtk_drawing_area_new();
    gtk_widget_add_events(area_vis, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(area_vis, "draw", G_CALLBACK(cb_vis_dibujar), NULL);
    g_signal_connect(area_vis, "button-press-event", G_CALLBACK(cb_vis_click), NULL);
    gtk_container_add(GTK_CONTAINER(ventana_vis), area_vis);
    gtk_widget_show_all(ventana_vis);
    if (vis_timer == 0)
      vis_timer = g_timeout_add(33, cb_vis_tick, NULL);
  } else {
    gtk_widget_show_all(ventana_vis);
    gtk_window_present(GTK_WINDOW(ventana_vis));
  }
}

/* ---------------- CD de audio y entrada de línea ---------------- */
static void cb_reproducir_cd(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  const char *devs[] = {"/dev/sr0", "/dev/cdrom", "/dev/dvd", NULL};
  const char *dev = NULL;
  for (int i = 0; devs[i]; i++)
    if (g_file_test(devs[i], G_FILE_TEST_EXISTS)) {
      dev = devs[i];
      break;
    }
  if (!dev) {
    aviso("No hay ninguna unidad de CD/DVD conectada.");
    return;
  }
  gchar *uri = g_strdup_printf("cdda://%s", dev);
  reproducir_uri(uri, "CD de audio");
  g_free(uri);
}

static GPid pid_linea = 0;

static void cb_entrada_linea(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  if (pid_linea > 0) {
    kill(pid_linea, SIGTERM);
    g_spawn_close_pid(pid_linea);
    pid_linea = 0;
    aviso("Entrada de línea detenida.");
    return;
  }
  gchar *gl = g_find_program_in_path("gst-launch-1.0");
  if (!gl) {
    aviso("Falta gst-launch-1.0 para la entrada de línea.");
    return;
  }
  const gchar *argv[] = { gl, "-q", "pulsesrc", "!", "audioconvert", "!",
                          "audioresample", "!", "autoaudiosink", NULL };
  GError *e = NULL;
  if (!g_spawn_async(NULL, (gchar **)argv, NULL,
                     G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD,
                     NULL, NULL, &pid_linea, &e)) {
    gchar *msg = g_strdup_printf("No pude abrir la entrada de línea: %s",
                                 e ? e->message : "error");
    aviso(msg);
    g_free(msg);
    if (e)
      g_error_free(e);
    g_free(gl);
    return;
  }
  g_free(gl);
  aviso("Entrada de línea activa (micrófono o entrada auxiliar).\n"
        "Vuelve a pulsar «Entrada de línea» para detenerla.");
}

/* ---------------- Transmisión a servidor (SHOUTcast / Icecast) ---------------- */
static GtkWidget *ventana_tx = NULL;
static GtkWidget *tx_host = NULL, *tx_port = NULL, *tx_proto = NULL;
static GtkWidget *tx_mount = NULL, *tx_user = NULL, *tx_pass = NULL;
static GtkWidget *tx_formato = NULL, *tx_bitrate = NULL;
static GtkWidget *tx_mic_on = NULL, *tx_mic_scale = NULL, *tx_mic_label = NULL;
static GtkWidget *tx_estado = NULL, *tx_boton = NULL;
static GstElement *tx_pipe = NULL;
static GstElement *tx_vol = NULL;
static void *tx_bus = NULL;
static guint tx_timer = 0;
/* Servidor local de stream (audio + video) */
static GPid srv_pid = 0;
static guint srv_watch = 0;
static GtkWidget *srv_boton = NULL;
static GtkWidget *srv_estado = NULL;

static GPid ice_pid = 0;
static guint ice_watch = 0;
static GtkWidget *ice_boton = NULL;
static GtkWidget *ice_estado = NULL;

static gchar *tx_archivo_config(void)
{
  gchar *dir = carpeta_datos();
  gchar *ruta = g_build_filename(dir, "stream.txt", NULL);
  g_free(dir);
  return ruta;
}

static gchar *tx_citar(const char *s)
{
  GString *g = g_string_new("\"");
  for (const char *p = s ? s : ""; *p; p++) {
    if (*p == '"' || *p == '\\')
      g_string_append_c(g, '\\');
    g_string_append_c(g, *p);
  }
  g_string_append_c(g, '"');
  return g_string_free(g, FALSE);
}

static void tx_cargar_config(void)
{
  GKeyFile *kf = g_key_file_new();
  gchar *ruta = tx_archivo_config();
  if (g_key_file_load_from_file(kf, ruta, G_KEY_FILE_NONE, NULL)) {
    gchar *v;
    if ((v = g_key_file_get_string(kf, "stream", "host", NULL))) { gtk_entry_set_text(GTK_ENTRY(tx_host), v); g_free(v); }
    if ((v = g_key_file_get_string(kf, "stream", "mount", NULL))) { gtk_entry_set_text(GTK_ENTRY(tx_mount), v); g_free(v); }
    if ((v = g_key_file_get_string(kf, "stream", "user", NULL))) { gtk_entry_set_text(GTK_ENTRY(tx_user), v); g_free(v); }
    if ((v = g_key_file_get_string(kf, "stream", "pass", NULL))) { gtk_entry_set_text(GTK_ENTRY(tx_pass), v); g_free(v); }
    if ((v = g_key_file_get_string(kf, "stream", "proto", NULL))) {
      gtk_combo_box_set_active(GTK_COMBO_BOX(tx_proto), g_strcmp0(v, "http") == 0 ? 1 : 0);
      g_free(v);
    }
    int puerto = g_key_file_get_integer(kf, "stream", "port", NULL);
    if (puerto > 0) gtk_spin_button_set_value(GTK_SPIN_BUTTON(tx_port), puerto);
    int bitrate = g_key_file_get_integer(kf, "stream", "bitrate", NULL);
    if (bitrate > 0) gtk_spin_button_set_value(GTK_SPIN_BUTTON(tx_bitrate), bitrate);
    if ((v = g_key_file_get_string(kf, "stream", "formato", NULL))) {
      gtk_combo_box_set_active(GTK_COMBO_BOX(tx_formato), g_strcmp0(v, "mp3") == 0 ? 1 : 0);
      g_free(v);
    }
    int mdb = g_key_file_get_integer(kf, "stream", "micro_db", NULL);
    gtk_range_set_value(GTK_RANGE(tx_mic_scale), mdb);
    if (g_key_file_get_boolean(kf, "stream", "micro_on", NULL) == FALSE &&
        g_key_file_has_key(kf, "stream", "micro_on", NULL))
      gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(tx_mic_on), FALSE);
  }
  g_key_file_free(kf);
  g_free(ruta);
}

static void tx_guardar_config(void)
{
  GKeyFile *kf = g_key_file_new();
  g_key_file_set_string(kf, "stream", "host", gtk_entry_get_text(GTK_ENTRY(tx_host)));
  g_key_file_set_integer(kf, "stream", "port", gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(tx_port)));
  g_key_file_set_string(kf, "stream", "proto", gtk_combo_box_get_active(GTK_COMBO_BOX(tx_proto)) == 1 ? "http" : "icy");
  g_key_file_set_string(kf, "stream", "mount", gtk_entry_get_text(GTK_ENTRY(tx_mount)));
  g_key_file_set_string(kf, "stream", "user", gtk_entry_get_text(GTK_ENTRY(tx_user)));
  g_key_file_set_string(kf, "stream", "pass", gtk_entry_get_text(GTK_ENTRY(tx_pass)));
  g_key_file_set_string(kf, "stream", "formato", gtk_combo_box_get_active(GTK_COMBO_BOX(tx_formato)) == 1 ? "mp3" : "ogg");
  g_key_file_set_integer(kf, "stream", "bitrate", gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(tx_bitrate)));
  g_key_file_set_integer(kf, "stream", "micro_db", (int)gtk_range_get_value(GTK_RANGE(tx_mic_scale)));
  g_key_file_set_boolean(kf, "stream", "micro_on", gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(tx_mic_on)));
  gchar *ruta = tx_archivo_config();
  g_key_file_save_to_file(kf, ruta, NULL);
  g_chmod(ruta, 0600);
  g_free(ruta);
  g_key_file_free(kf);
}

static void tx_aplicar_micro(void)
{
  gboolean encendido = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(tx_mic_on));
  gdouble db = gtk_range_get_value(GTK_RANGE(tx_mic_scale));
  gdouble ganancia = encendido ? pow(10.0, db / 20.0) : 0.0;
  if (tx_vol)
    g_object_set(G_OBJECT(tx_vol), "volume", ganancia, NULL);
  gchar *txt = g_strdup_printf(encendido ? "Micrófono: %+.0f dB" : "Micrófono: silenciado (%+.0f dB)", db);
  gtk_label_set_text(GTK_LABEL(tx_mic_label), txt);
  g_free(txt);
}

static void tx_cb_micro(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  tx_aplicar_micro();
}

static void tx_detener(void)
{
  if (tx_pipe) {
    fn_set_state(tx_pipe, GST_STATE_NULL);
    if (fn_object_unref)
      fn_object_unref(tx_pipe);
    tx_pipe = NULL;
    tx_vol = NULL;
  }
  if (tx_bus) {
    if (fn_object_unref)
      fn_object_unref(tx_bus);
    tx_bus = NULL;
  }
  if (tx_timer) {
    g_source_remove(tx_timer);
    tx_timer = 0;
  }
  if (tx_boton) gtk_button_set_label(GTK_BUTTON(tx_boton), "Iniciar transmisión");
  if (tx_estado) gtk_label_set_text(GTK_LABEL(tx_estado), "Detenida");
}

static gboolean tx_vigilar(gpointer datos)
{
  (void)datos;
  if (!tx_pipe || !tx_bus || !fn_bus_timed_pop_filtered)
    return G_SOURCE_CONTINUE;
  void *msg = fn_bus_timed_pop_filtered(tx_bus, 0, 2 /* error */);
  if (!msg)
    msg = fn_bus_timed_pop_filtered(tx_bus, 0, 1 /* eos */);
  if (!msg)
    return G_SOURCE_CONTINUE;
  gchar *aviso_txt = NULL;
  if (g_strcmp0(fn_message_type_name ? fn_message_type_name(msg) : "", "error") == 0) {
    GError *e = NULL;
    gchar *depurar = NULL;
    fn_message_parse_error(msg, &e, &depurar);
    aviso_txt = g_strdup_printf("Se perdió la transmisión: %s", e ? e->message : "error de red");
    if (e) g_error_free(e);
    g_free(depurar);
  } else {
    aviso_txt = g_strdup("No se pudo conectar al servidor o el servidor cerró la transmisión.");
  }
  fn_message_unref(msg);
  tx_detener();
  aviso(aviso_txt);
  g_free(aviso_txt);
  return G_SOURCE_CONTINUE;
}

static void tx_iniciar(void)
{
  if (!fn_parse_launch || !fn_set_state || !fn_bin_get_by_name) {
    aviso("GStreamer no tiene el módulo de transmisión disponible.");
    return;
  }
  gchar *host = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(tx_host))));
  gchar *mount = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(tx_mount))));
  gchar *user = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(tx_user))));
  gchar *pass = g_strdup(gtk_entry_get_text(GTK_ENTRY(tx_pass)));
  int port = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(tx_port));
  int bitrate = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(tx_bitrate));
  gboolean mp3 = gtk_combo_box_get_active(GTK_COMBO_BOX(tx_formato)) == 1;
  gboolean icecast2 = gtk_combo_box_get_active(GTK_COMBO_BOX(tx_proto)) == 1;
  if (!*host) {
    aviso("Escribe la dirección del servidor.");
    g_free(host); g_free(mount); g_free(user); g_free(pass);
    return;
  }
  if (!*mount) {
    g_free(mount);
    mount = g_strdup("/stream");
  }
  if (mount[0] != '/') {
    gchar *m2 = g_strdup_printf("/%s", mount);
    g_free(mount);
    mount = m2;
  }
  if (!*user) {
    g_free(user);
    user = g_strdup("source");
  }
  gchar *qh = tx_citar(host), *qm = tx_citar(mount), *qu = tx_citar(user), *qp = tx_citar(pass);
  gchar *codificador = mp3
    ? g_strdup_printf("lamemp3enc target=bitrate bitrate=%d", bitrate)
    : g_strdup("vorbisenc ! oggmux");
  gchar *pipe;
  if (icecast2)
    pipe = g_strdup_printf(
        "pulsesrc name=mic ! audioconvert ! audioresample ! volume name=vol volume=1.0 ! "
        "%s ! shout2send ip=%s port=%d username=%s password=%s mount=%s protocol=http",
        codificador, qh, port, qu, qp, qm);
  else
    pipe = g_strdup_printf(
        "pulsesrc name=mic ! audioconvert ! audioresample ! volume name=vol volume=1.0 ! "
        "%s ! shout2send ip=%s port=%d password=%s mount=%s protocol=icy",
        codificador, qh, port, qp, qm);
  GError *e = NULL;
  GstElement *p = fn_parse_launch(pipe, &e);
  if (!p) {
    gchar *msg = g_strdup_printf("No pude crear la transmisión: %s", e ? e->message : "pipeline no válido");
    aviso(msg);
    g_free(msg);
    if (e) g_error_free(e);
  } else {
    tx_pipe = p;
    tx_vol = fn_bin_get_by_name(p, "vol");
    tx_aplicar_micro();
    gint r = fn_set_state(p, GST_STATE_PLAYING);
    if (r == 0) {
      aviso("No pude abrir el micrófono o conectar al servidor.");
      tx_detener();
    } else {
      tx_guardar_config();
      tx_bus = fn_get_bus ? fn_get_bus(p) : NULL;
      if (tx_timer)
        g_source_remove(tx_timer);
      tx_timer = g_timeout_add(400, tx_vigilar, NULL);
      gtk_button_set_label(GTK_BUTTON(tx_boton), "Detener transmisión");
      gchar *txt = g_strdup_printf("Transmitiendo a %s:%d%s (%s %d kbps)",
                                   host, port, mount, mp3 ? "MP3" : "OGG Vorbis", bitrate);
      gtk_label_set_text(GTK_LABEL(tx_estado), txt);
      g_free(txt);
    }
  }
  g_free(codificador); g_free(pipe); g_free(qh); g_free(qm); g_free(qu); g_free(qp);
  g_free(host); g_free(mount); g_free(user); g_free(pass);
}


static void srv_detener(void)
{
  if (srv_pid > 0) {
    kill(srv_pid, SIGTERM);
    srv_pid = 0;
  }
  if (srv_watch) {
    g_source_remove(srv_watch);
    srv_watch = 0;
  }
  if (srv_boton) gtk_button_set_label(GTK_BUTTON(srv_boton), "Iniciar servidor de stream");
  if (srv_estado) gtk_label_set_text(GTK_LABEL(srv_estado), "Servidor detenido");
}

static void srv_child_watch(GPid pid, gint status, gpointer datos)
{
  (void)pid; (void)status; (void)datos;
  srv_pid = 0;
  if (srv_watch) { g_source_remove(srv_watch); srv_watch = 0; }
  if (srv_boton) gtk_button_set_label(GTK_BUTTON(srv_boton), "Iniciar servidor de stream");
  if (srv_estado) gtk_label_set_text(GTK_LABEL(srv_estado), "Servidor detenido");
}

static void srv_iniciar(void)
{
  if (srv_pid > 0) {
    srv_detener();
    return;
  }
  gchar *cmd = g_strdup(
      "gst-launch-1.0 ximagesrc display-name=:1.0 use-damage=false ! "
      "videoconvert ! videoscale ! video/x-raw,width=1280,height=720,framerate=15/1 ! "
      "openh264enc ! h264parse ! queue ! mpegtsmux name=mux ! "
      "tcpserversink host=0.0.0.0 port=8090 pulsesrc ! audioconvert ! audioresample ! "
      "voaacenc ! aacparse ! queue ! mux.");
  gchar **argv = NULL;
  g_shell_parse_argv(cmd, NULL, &argv, NULL);
  g_free(cmd);
  if (!argv) {
    aviso("No pude preparar el servidor de stream.");
    return;
  }
  GError *e = NULL;
  if (!g_spawn_async(NULL, argv, NULL,
                     G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD,
                     NULL, NULL, &srv_pid, &e)) {
    gchar *msg = g_strdup_printf("No pude iniciar el servidor: %s", e ? e->message : "error");
    aviso(msg);
    g_free(msg);
    if (e) g_error_free(e);
    g_strfreev(argv);
    return;
  }
  g_strfreev(argv);
  srv_watch = g_child_watch_add(srv_pid, srv_child_watch, NULL);
  if (srv_boton) gtk_button_set_label(GTK_BUTTON(srv_boton), "Detener servidor de stream");
  if (srv_estado) gtk_label_set_text(GTK_LABEL(srv_estado), "Servidor en marcha en tcp://IP:8090 (MPEG-TS)");
}

static gchar *ice_ruta_binario(void)
{
  const char *candidatos[] = {
    "/usr/bin/icecast2",
    "/usr/bin/icecast2",
    NULL
  };
  for (int i = 0; candidatos[i]; i++) {
    if (g_file_test(candidatos[i], G_FILE_TEST_IS_EXECUTABLE))
      return g_strdup(candidatos[i]);
  }
  return NULL;
}

static void ice_detener(void)
{
  if (ice_pid > 0) {
    kill(ice_pid, SIGTERM);
    ice_pid = 0;
  }
  if (ice_watch) {
    g_source_remove(ice_watch);
    ice_watch = 0;
  }
  tx_detener();
  if (ice_boton) gtk_button_set_label(GTK_BUTTON(ice_boton), "Iniciar servidor Icecast local y transmitir");
  if (ice_estado) gtk_label_set_text(GTK_LABEL(ice_estado), "Servidor Icecast detenido");
}

static void ice_child_watch(GPid pid, gint status, gpointer datos)
{
  (void)pid; (void)status; (void)datos;
  ice_pid = 0;
  if (ice_watch) { g_source_remove(ice_watch); ice_watch = 0; }
  if (ice_boton) gtk_button_set_label(GTK_BUTTON(ice_boton), "Iniciar servidor Icecast local y transmitir");
  if (ice_estado) gtk_label_set_text(GTK_LABEL(ice_estado), "Servidor Icecast detenido");
}

static void ice_generar_config(int puerto)
{
  gchar *dir = carpeta_datos();
  g_mkdir_with_parents(dir, 0755);
  gchar *logdir = g_build_filename(dir, "icecast_logs", NULL);
  g_mkdir_with_parents(logdir, 0755);
  gchar *ruta = g_build_filename(dir, "icecast.xml", NULL);
  gchar *xml = g_strdup_printf(
      "<?xml version=\"1.0\"?>\n"
      "<icecast>\n"
      "  <limits><clients>100</clients><sources>10</sources></limits>\n"
      "  <authentication>\n"
      "    <source-password>hackme</source-password>\n"
      "    <relay-password>hackme</relay-password>\n"
      "    <admin-user>admin</admin-user>\n"
      "    <admin-password>hackme</admin-password>\n"
      "  </authentication>\n"
      "  <hostname>localhost</hostname>\n"
      "  <listen-socket><port>%d</port></listen-socket>\n"
      "  <fileserve>1</fileserve>\n"
      "  <paths>\n"
      "    <basedir>/usr/share/icecast2</basedir>\n"
      "    <logdir>%s</logdir>\n"
      "    <webroot>/usr/share/icecast2/web</webroot>\n"
      "    <adminroot>/usr/share/icecast2/admin</adminroot>\n"
      "  </paths>\n"
      "  <logging><accesslog>access.log</accesslog><errorlog>error.log</errorlog><loglevel>3</loglevel></logging>\n"
      "</icecast>\n",
      puerto, logdir);
  g_file_set_contents(ruta, xml, -1, NULL);
  g_free(xml);
  g_free(ruta);
  g_free(logdir);
  g_free(dir);
}

static void ice_iniciar(void)
{
  if (ice_pid > 0) {
    ice_detener();
    return;
  }
  gchar *bin = ice_ruta_binario();
  if (!bin) {
    aviso("No se encontró icecast2. Instálalo o colócalo en la ruta esperada.");
    return;
  }
  int puerto = 8000;
  ice_generar_config(puerto);
  gchar *dir = carpeta_datos();
  gchar *cfg = g_build_filename(dir, "icecast.xml", NULL);
  g_free(dir);
  gchar **argv = NULL;
  gchar *cmd = g_strdup_printf("%s -c %s", bin, cfg);
  g_shell_parse_argv(cmd, NULL, &argv, NULL);
  g_free(cmd);
  if (!argv) {
    aviso("No pude preparar el servidor Icecast.");
    g_free(bin); g_free(cfg);
    return;
  }
  GError *e = NULL;
  if (!g_spawn_async(NULL, argv, NULL,
                     G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD,
                     NULL, NULL, &ice_pid, &e)) {
    gchar *msg = g_strdup_printf("No pude iniciar Icecast: %s", e ? e->message : "error");
    aviso(msg);
    g_free(msg);
    if (e) g_error_free(e);
    g_strfreev(argv);
    g_free(bin); g_free(cfg);
    return;
  }
  g_strfreev(argv);
  ice_watch = g_child_watch_add(ice_pid, ice_child_watch, NULL);
  if (ice_boton) gtk_button_set_label(GTK_BUTTON(ice_boton), "Detener servidor Icecast local");
  if (ice_estado) gtk_label_set_text(GTK_LABEL(ice_estado), "Icecast en marcha en 127.0.0.1:8000");

  /* Rellenar los campos y transmitir */
  gtk_entry_set_text(GTK_ENTRY(tx_host), "127.0.0.1");
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(tx_port), puerto);
  gtk_combo_box_set_active(GTK_COMBO_BOX(tx_proto), 1); /* Icecast */
  gtk_entry_set_text(GTK_ENTRY(tx_mount), "/stream");
  gtk_entry_set_text(GTK_ENTRY(tx_user), "source");
  gtk_entry_set_text(GTK_ENTRY(tx_pass), "hackme");
  gtk_combo_box_set_active(GTK_COMBO_BOX(tx_formato), 1); /* MP3 */
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(tx_bitrate), 128);

  /* Esperar un momento a que Icecast arranque */
  usleep(1200000);
  tx_iniciar();

  g_free(bin); g_free(cfg);
}

static void cb_ice_boton(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  if (ice_pid > 0)
    ice_detener();
  else
    ice_iniciar();
}

static void cb_tx_boton(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  if (tx_pipe)
    tx_detener();
  else
    tx_iniciar();
}

static void cb_srv_boton(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  if (srv_pid > 0)
    srv_detener();
  else
    srv_iniciar();
}

static void cb_transmision(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  if (ventana_tx) {
    gtk_widget_show_all(ventana_tx);
    gtk_window_present(GTK_WINDOW(ventana_tx));
    return;
  }
  ventana_tx = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(ventana_tx), "Transmisión · Radio online (SHOUTcast / Icecast)");
  gtk_window_set_default_size(GTK_WINDOW(ventana_tx), 520, -1);
  gtk_container_set_border_width(GTK_CONTAINER(ventana_tx), 12);
  g_signal_connect(ventana_tx, "delete-event", G_CALLBACK(ocultar_al_cerrar), NULL);

  GtkWidget *caja = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_container_add(GTK_CONTAINER(ventana_tx), caja);
  GtkWidget *g = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(g), 6);
  gtk_grid_set_column_spacing(GTK_GRID(g), 10);

  tx_host = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(tx_host), "servidor.ejemplo.com o 127.0.0.1");
  gtk_entry_set_width_chars(GTK_ENTRY(tx_host), 26);
  tx_port = gtk_spin_button_new_with_range(1, 65535, 1);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(tx_port), 8000);
  tx_proto = gtk_combo_box_text_new();
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(tx_proto), "SHOUTcast (ICY)");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(tx_proto), "Icecast 2 (HTTP)");
  gtk_combo_box_set_active(GTK_COMBO_BOX(tx_proto), 0);
  tx_mount = gtk_entry_new();
  gtk_entry_set_text(GTK_ENTRY(tx_mount), "/stream");
  tx_user = gtk_entry_new();
  gtk_entry_set_text(GTK_ENTRY(tx_user), "source");
  tx_pass = gtk_entry_new();
  gtk_entry_set_visibility(GTK_ENTRY(tx_pass), FALSE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(tx_pass), "contraseña del servidor");
  tx_formato = gtk_combo_box_text_new();
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(tx_formato), "OGG Vorbis");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(tx_formato), "MP3");
  gtk_combo_box_set_active(GTK_COMBO_BOX(tx_formato), 0);
  tx_bitrate = gtk_spin_button_new_with_range(32, 320, 32);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(tx_bitrate), 128);

  int fila = 0;
  #define TX_FILA(et, wd) do { \
    GtkWidget *l = gtk_label_new(et); \
    gtk_label_set_xalign(GTK_LABEL(l), 0.0); \
    gtk_grid_attach(GTK_GRID(g), l, 0, fila, 1, 1); \
    gtk_grid_attach(GTK_GRID(g), wd, 1, fila, 1, 1); \
    gtk_widget_set_hexpand(wd, TRUE); \
    fila++; \
  } while (0)
  TX_FILA("Servidor", tx_host);
  TX_FILA("Puerto", tx_port);
  TX_FILA("Tipo de servidor", tx_proto);
  TX_FILA("Montaje", tx_mount);
  TX_FILA("Usuario", tx_user);
  TX_FILA("Contraseña", tx_pass);
  TX_FILA("Formato", tx_formato);
  TX_FILA("Bitrate (kbps)", tx_bitrate);
  #undef TX_FILA
  gtk_box_pack_start(GTK_BOX(caja), g, FALSE, FALSE, 0);

  GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_box_pack_start(GTK_BOX(caja), sep, FALSE, FALSE, 2);

  GtkWidget *bm = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  tx_mic_on = gtk_check_button_new_with_label("Micrófono activo");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(tx_mic_on), TRUE);
  tx_mic_label = gtk_label_new("Micrófono: +0 dB");
  gtk_box_pack_start(GTK_BOX(bm), tx_mic_on, FALSE, FALSE, 0);
  gtk_box_pack_end(GTK_BOX(bm), tx_mic_label, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(caja), bm, FALSE, FALSE, 0);
  tx_mic_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -40, 12, 1);
  gtk_range_set_value(GTK_RANGE(tx_mic_scale), 0);
  gtk_scale_set_value_pos(GTK_SCALE(tx_mic_scale), GTK_POS_RIGHT);
  gtk_box_pack_start(GTK_BOX(caja), tx_mic_scale, FALSE, FALSE, 0);

  tx_estado = gtk_label_new("Detenida");
  gtk_label_set_xalign(GTK_LABEL(tx_estado), 0.0);
  gtk_box_pack_start(GTK_BOX(caja), tx_estado, FALSE, FALSE, 0);
  tx_boton = gtk_button_new_with_label("Iniciar transmisión");
  gtk_box_pack_start(GTK_BOX(caja), tx_boton, FALSE, FALSE, 0);

  GtkWidget *sep2 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_box_pack_start(GTK_BOX(caja), sep2, FALSE, FALSE, 2);

  srv_boton = gtk_button_new_with_label("Iniciar servidor de stream");
  gtk_box_pack_start(GTK_BOX(caja), srv_boton, FALSE, FALSE, 0);
  srv_estado = gtk_label_new("Servidor detenido");
  gtk_label_set_xalign(GTK_LABEL(srv_estado), 0.0);
  gtk_box_pack_start(GTK_BOX(caja), srv_estado, FALSE, FALSE, 0);

  GtkWidget *sep3 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_box_pack_start(GTK_BOX(caja), sep3, FALSE, FALSE, 2);

  ice_boton = gtk_button_new_with_label("Iniciar servidor Icecast local y transmitir");
  gtk_box_pack_start(GTK_BOX(caja), ice_boton, FALSE, FALSE, 0);
  ice_estado = gtk_label_new("Servidor Icecast detenido");
  gtk_label_set_xalign(GTK_LABEL(ice_estado), 0.0);
  gtk_box_pack_start(GTK_BOX(caja), ice_estado, FALSE, FALSE, 0);
  GtkWidget *nota3 = gtk_label_new("Crea un servidor Icecast en este equipo (puerto 8000) y transmite a él.\nLos oyentes se conectan a http://IP:8000/stream");
  gtk_label_set_xalign(GTK_LABEL(nota3), 0.0);
  gtk_style_context_add_class(gtk_widget_get_style_context(nota3), "dim-label");
  gtk_label_set_line_wrap(GTK_LABEL(nota3), TRUE);
  gtk_box_pack_start(GTK_BOX(caja), nota3, FALSE, FALSE, 0);
  GtkWidget *nota2 = gtk_label_new("Servidor local de audio y vídeo (H.264 + AAC) en el puerto 8090.\nLos clientes se conectan con: ffplay tcp://IP:8090");
  gtk_label_set_xalign(GTK_LABEL(nota2), 0.0);
  gtk_style_context_add_class(gtk_widget_get_style_context(nota2), "dim-label");
  gtk_label_set_line_wrap(GTK_LABEL(nota2), TRUE);
  gtk_box_pack_start(GTK_BOX(caja), nota2, FALSE, FALSE, 0);

  GtkWidget *nota = gtk_label_new("Se transmite el micrófono (entrada por defecto). \nEl volumen del micrófono se cambia en vivo mientras transmites.");
  gtk_label_set_xalign(GTK_LABEL(nota), 0.0);
  gtk_style_context_add_class(gtk_widget_get_style_context(nota), "dim-label");
  gtk_label_set_line_wrap(GTK_LABEL(nota), TRUE);
  gtk_box_pack_start(GTK_BOX(caja), nota, FALSE, FALSE, 0);

  g_signal_connect(tx_mic_scale, "value-changed", G_CALLBACK(tx_cb_micro), NULL);
  g_signal_connect(tx_mic_on, "toggled", G_CALLBACK(tx_cb_micro), NULL);
  g_signal_connect(tx_boton, "clicked", G_CALLBACK(cb_tx_boton), NULL);
  g_signal_connect(srv_boton, "clicked", G_CALLBACK(cb_srv_boton), NULL);
  g_signal_connect(ice_boton, "clicked", G_CALLBACK(cb_ice_boton), NULL);

  tx_cargar_config();
  tx_aplicar_micro();
  gtk_widget_show_all(ventana_tx);
}

static void aplicar_atenuador(void)
{
  if (!atenuador)
    return;
  /* Deja 3 dB de margen: 1.0 se convierte en 0.7 y no satura la salida */
  g_object_set(atenuador, "amplification",
               (audio_mejorado ? 0.7 : 1.0) * factor_fundido, NULL);
}

static gboolean crear_cadena_audio(void)
{
  if (!fn_parse_launch || !playbin)
    return FALSE;
  /* Cadena de filtros: convierte, remuestrea, ecualiza y limita los picos.
     Se monta como bin (no como pipeline) para que playbin pueda insertarla. */
  GError *e = NULL;
  gchar *cadena = g_strdup_printf(
      "audioconvert ! audioresample ! %s"
      "equalizer-10bands name=eq ! "
      "audioamplify name=pre ! audiopanorama name=pan ! "
      "audioamplify name=amp amplification=0.7 ! volume name=vol ! "
      "audioconvert ! spectrum name=spec bands=32 interval=50000000 ! "
      "audioconvert ! autoaudiosink",
      normalizar_rg ? "rgvolume name=rg ! " : "");
  filtro_audio = fn_parse_bin(cadena, TRUE, &e);
  g_free(cadena);
  if (!filtro_audio) {
    if (e)
      g_error_free(e);
    return FALSE;
  }
  ecualizador = fn_bin_get_by_name(filtro_audio, "eq");
  preamplificador = fn_bin_get_by_name(filtro_audio, "pre");
  panorama = fn_bin_get_by_name(filtro_audio, "pan");
  atenuador = fn_bin_get_by_name(filtro_audio, "amp");
  volumen_audio = fn_bin_get_by_name(filtro_audio, "vol");
  espectro = fn_bin_get_by_name(filtro_audio, "spec");
  g_object_set(playbin, "audio-sink", filtro_audio, NULL);
  aplicar_eq();
  aplicar_pan(balance_audio);
  aplicar_atenuador();
  aplicar_volumen(0.8);
  return TRUE;
}

/* Rehace la cadena de audio al cambiar ReplayGain, sin cortar la pista */
static void recrear_cadena_audio(void)
{
  if (!playbin)
    return;
  GstElement *viejo = filtro_audio;
  filtro_audio = NULL;
  ecualizador = NULL;
  preamplificador = NULL;
  panorama = NULL;
  atenuador = NULL;
  volumen_audio = NULL;
  espectro = NULL;

  if (!crear_cadena_audio()) {
    filtro_audio = viejo;
    return;
  }
  if (viejo)
    g_object_unref(viejo);
}

static void cb_rg(GtkToggleButton *b, gpointer datos)
{
  (void)datos;
  normalizar_rg = gtk_toggle_button_get_active(b);
  recrear_cadena_audio();
}

static void cb_slider_eq(GtkRange *r, gpointer datos)
{
  gint cual = GPOINTER_TO_INT(datos);
  gdouble v = gtk_range_get_value(r);
  /* El diálogo mueve 3 grupos; la ventana de la skin mueve las 10 bandas */
  if (cual == 0) {
    eq_graves = v;
    for (int i = 0; i < 3; i++)
      eq_bandas[i] = v;
  } else if (cual == 1) {
    eq_medios = v;
    for (int i = 3; i < 7; i++)
      eq_bandas[i] = v;
  } else {
    eq_agudos = v;
    for (int i = 7; i < 10; i++)
      eq_bandas[i] = v;
  }
  aplicar_eq();
  if (area_eq)
    gtk_widget_queue_draw(area_eq);
}

static void cb_atenuador(GtkToggleButton *b, gpointer datos)
{
  (void)datos;
  audio_mejorado = gtk_toggle_button_get_active(b);
  aplicar_atenuador();
}

static void cb_balance(GtkRange *r, gpointer datos)
{
  (void)datos;
  aplicar_pan(gtk_range_get_value(r) / 100.0);
}

static void cb_fundido(GtkToggleButton *b, gpointer datos)
{
  (void)datos;
  fundido_activo = gtk_toggle_button_get_active(b);
  if (!fundido_activo) {
    factor_fundido = 1.0;
    aplicar_atenuador();
  }
}

static void cb_avisos(GtkToggleButton *b, gpointer datos)
{
  (void)datos;
  avisos_activos = gtk_toggle_button_get_active(b);
}

static void cb_audio_dialogo(GtkWidget *w, gpointer datos);
static void cb_cargar_skin_dialogo(GtkWidget *w, gpointer datos);
static void cb_quitar_skin(GtkWidget *w, gpointer datos);
static void crear_area_eq(void);

static void cb_mostrar_eq(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  crear_area_eq();
  if (area_eq) gtk_widget_show(area_eq);
  if (modulo_wrapper[1]) gtk_widget_show(modulo_wrapper[1]);
  if (skin.activa)
    ventana_ajustar_tamano();
}

static GtkWidget *escala_etiquetada(GtkGrid *g, int fila, const char *texto,
                                   gdouble valor, int cual)
{
  GtkWidget *l = gtk_label_new(texto);
  gtk_widget_set_halign(l, GTK_ALIGN_START);
  GtkWidget *s = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -12, 12, 1);
  gtk_range_set_value(GTK_RANGE(s), valor);
  gtk_scale_set_value_pos(GTK_SCALE(s), GTK_POS_RIGHT);
  gtk_scale_set_digits(GTK_SCALE(s), 0);
  g_signal_connect(s, "value-changed", G_CALLBACK(cb_slider_eq), GINT_TO_POINTER(cual));
  gtk_grid_attach(g, l, 0, fila, 1, 1);
  gtk_grid_attach(g, s, 1, fila, 1, 1);
  return s;
}

static void cb_audio_dialogo(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Audio", GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
      "Cerrar", GTK_RESPONSE_CLOSE, NULL);

  GtkWidget *caja = gtk_dialog_get_content_area(GTK_DIALOG(d));
  gtk_container_set_border_width(GTK_CONTAINER(caja), 12);

  GtkWidget *g = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(g), 8);
  gtk_grid_set_column_spacing(GTK_GRID(g), 10);

  GtkWidget *titulo = gtk_label_new("Ecualizador (dB)");
  gtk_widget_set_halign(titulo, GTK_ALIGN_START);
  gtk_grid_attach(GTK_GRID(g), titulo, 0, 0, 2, 1);

  escala_etiquetada(GTK_GRID(g), 1, "Graves", eq_graves, 0);
  escala_etiquetada(GTK_GRID(g), 2, "Medios", eq_medios, 1);
  escala_etiquetada(GTK_GRID(g), 3, "Agudos", eq_agudos, 2);

  /* Balance: izquierda (-100) a derecha (+100) */
  GtkWidget *l_bal = gtk_label_new("Balance");
  gtk_widget_set_halign(l_bal, GTK_ALIGN_START);
  GtkWidget *s_bal = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -100, 100, 5);
  gtk_range_set_value(GTK_RANGE(s_bal), balance_audio * 100.0);
  gtk_scale_set_value_pos(GTK_SCALE(s_bal), GTK_POS_RIGHT);
  gtk_scale_set_digits(GTK_SCALE(s_bal), 0);
  g_signal_connect(s_bal, "value-changed", G_CALLBACK(cb_balance), NULL);
  gtk_grid_attach(GTK_GRID(g), l_bal, 0, 4, 1, 1);
  gtk_grid_attach(GTK_GRID(g), s_bal, 1, 4, 1, 1);

  GtkWidget *chk = gtk_check_button_new_with_label("Evitar distorsión (deja 3 dB de margen)");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk), audio_mejorado);
  g_signal_connect(chk, "toggled", G_CALLBACK(cb_atenuador), NULL);
  gtk_grid_attach(GTK_GRID(g), chk, 0, 5, 2, 1);

  GtkWidget *chk_rg = gtk_check_button_new_with_label("Normalizar volumen (ReplayGain)");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk_rg), normalizar_rg);
  g_signal_connect(chk_rg, "toggled", G_CALLBACK(cb_rg), NULL);
  gtk_grid_attach(GTK_GRID(g), chk_rg, 0, 6, 2, 1);

  GtkWidget *chk_fund = gtk_check_button_new_with_label("Fundido al cambiar de pista");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk_fund), fundido_activo);
  g_signal_connect(chk_fund, "toggled", G_CALLBACK(cb_fundido), NULL);
  gtk_grid_attach(GTK_GRID(g), chk_fund, 0, 8, 2, 1);

  GtkWidget *chk_avis = gtk_check_button_new_with_label("Aviso al cambiar de pista");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk_avis), avisos_activos);
  g_signal_connect(chk_avis, "toggled", G_CALLBACK(cb_avisos), NULL);
  gtk_grid_attach(GTK_GRID(g), chk_avis, 0, 9, 2, 1);

  /* Preajustes del ecualizador, como el plugin DSP de Aria Player */
  GtkWidget *l_preset = gtk_label_new("Preajuste");
  gtk_widget_set_halign(l_preset, GTK_ALIGN_START);
  GtkWidget *c_preset = gtk_combo_box_text_new();
  for (int i = 0; PRESETS_NOMBRES[i]; i++)
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c_preset), PRESETS_NOMBRES[i]);
  gtk_combo_box_set_active(GTK_COMBO_BOX(c_preset), 0);
  g_signal_connect(c_preset, "changed", G_CALLBACK(cb_preset), NULL);
  gtk_grid_attach(GTK_GRID(g), l_preset, 0, 7, 1, 1);
  gtk_grid_attach(GTK_GRID(g), c_preset, 1, 7, 1, 1);

  GtkWidget *nota = gtk_label_new(
      "Con el margen activo, la salida baja 3 dB y no se satura.\n"
      "Si aún se oye distorsión, el archivo ya viene saturado o el volumen del sistema es alto.");
  gtk_label_set_line_wrap(GTK_LABEL(nota), TRUE);
  gtk_widget_set_halign(nota, GTK_ALIGN_START);
  gtk_grid_attach(GTK_GRID(g), nota, 0, 10, 2, 1);

  gtk_box_pack_start(GTK_BOX(caja), g, TRUE, TRUE, 0);
  gtk_widget_show_all(d);
  gtk_dialog_run(GTK_DIALOG(d));
  gtk_widget_destroy(d);
}

/* ---------------- Skins modernas de Aria Player (.wal / Wasabi) ---------------- */
static Moderno *moderna = NULL;
static GtkWidget *area_moderna = NULL;
static const char *arrastre_moderno = NULL;

static void moderno_slider_aplicar(const char *accion, double f)
{
  if (!accion)
    return;
  if (!g_ascii_strcasecmp(accion, "VOLUME")) {
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    silenciado = FALSE;
    aplicar_volumen(f);
    if (escala_vol) {
      cambiando_escala = TRUE;
      gtk_range_set_value(GTK_RANGE(escala_vol), f * 100.0);
      cambiando_escala = FALSE;
    }
  } else if (!g_ascii_strcasecmp(accion, "SEEK")) {
    if (duracion_ns <= 0 || !playbin)
      return;
    gint64 destino = (gint64)(f * (gdouble)duracion_ns);
    fn_seek_simple(playbin, GST_FORMAT_TIME,
                   GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, destino);
    posicion_ns = destino;
  }
  if (area_moderna)
    gtk_widget_queue_draw(area_moderna);
  skin_refrescar();
}

static void moderno_accion(const char *accion)
{
  if (!accion)
    return;
  if (!g_ascii_strcasecmp(accion, "PLAY")) {
    if (!reproduciendo)
      cb_play_pausa(NULL, NULL);
  } else if (!g_ascii_strcasecmp(accion, "PAUSE")) {
    if (reproduciendo)
      cb_play_pausa(NULL, NULL);
  } else if (!g_ascii_strcasecmp(accion, "STOP")) {
    cb_parar(NULL, NULL);
  } else if (!g_ascii_strcasecmp(accion, "NEXT")) {
    cb_siguiente(NULL, NULL);
  } else if (!g_ascii_strcasecmp(accion, "PREV")) {
    cb_anterior(NULL, NULL);
  } else if (!g_ascii_strcasecmp(accion, "EQ_TOGGLE")) {
    cb_mostrar_eq(NULL, NULL);
  } else if (!g_ascii_strcasecmp(accion, "CLOSE")) {
    gtk_widget_hide(ventana);
  } else if (!g_ascii_strcasecmp(accion, "MINIMIZE")) {
    gtk_window_iconify(GTK_WINDOW(ventana));
  }
}

static gboolean cb_dibujar_moderna(GtkWidget *w, cairo_t *cr, gpointer datos)
{
  (void)w;
  (void)datos;
  if (!moderna)
    return FALSE;
  gchar *base = titulo_actual ? g_path_get_basename(titulo_actual)
                              : g_strdup("Sin canción");
  gchar *tiempo = formatear_tiempo(posicion_ns);
  double fraccion = duracion_ns > 0 ? (double)posicion_ns / (double)duracion_ns : 0;
  double volumen = 0.8;
  if (escala_vol)
    volumen = gtk_range_get_value(GTK_RANGE(escala_vol)) / 100.0;
  int estado = reproduciendo ? 1 : (posicion_ns > 0 ? 2 : 0);

  ModernoEstado e = { base, tiempo, fraccion, volumen, estado };
  moderno_dibujar(moderna, cr, &e);
  g_free(base);
  g_free(tiempo);
  return FALSE;
}

static gboolean cb_moderna_press(GtkWidget *w, GdkEventButton *ev, gpointer datos)
{
  (void)w;
  (void)datos;
  if (ev->button != 1 || !moderna)
    return FALSE;
  ToqueModerno t = {0};
  if (!moderno_toque(moderna, ev->x, ev->y, &t))
    return FALSE;
  if (t.slider) {
    arrastre_moderno = t.accion;
    moderno_slider_aplicar(t.accion, t.fraccion);
    return TRUE;
  }
  moderno_accion(t.accion);
  return TRUE;
}

static gboolean cb_moderna_motion(GtkWidget *w, GdkEventMotion *ev, gpointer datos)
{
  (void)w;
  (void)datos;
  if (arrastre_moderno && (ev->state & GDK_BUTTON1_MASK)) {
    double f = moderno_fraccion(moderna, arrastre_moderno, ev->x);
    moderno_slider_aplicar(arrastre_moderno, f);
  }
  return FALSE;
}

static gboolean cb_moderna_release(GtkWidget *w, GdkEventButton *ev, gpointer datos)
{
  (void)w;
  (void)datos;
  if (ev->button == 1)
    arrastre_moderno = NULL;
  return FALSE;
}

static void moderno_aplicar(const char *ruta)
{
  gchar *error = NULL;
  Moderno *m = moderno_cargar(ruta, &error);
  if (!m) {
    GtkWidget *d = gtk_message_dialog_new(
        GTK_WINDOW(ventana), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
        "No pude abrir la skin moderna: %s", error ? error : "motivo desconocido");
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    g_free(error);
    return;
  }
  if (moderna)
    moderno_liberar(moderna);
  moderna = m;

  if (!area_moderna)
    return;
  gtk_widget_set_size_request(area_moderna, moderno_ancho(m), moderno_alto(m));
  gtk_window_resize(GTK_WINDOW(ventana), moderno_ancho(m) + 20,
                    moderno_alto(m) + 8 + 190 + 20);
  gtk_widget_show(area_moderna);
  if (modulo_wrapper[0]) gtk_widget_hide(modulo_wrapper[0]);
  gtk_widget_hide(area_skin);
  gtk_widget_hide(caja_normal);
  gtk_window_set_decorated(GTK_WINDOW(ventana), TRUE);
  gtk_container_set_border_width(GTK_CONTAINER(ventana), 10);
  if (modulo_wrapper[2]) gtk_widget_hide(modulo_wrapper[2]);
  if (area_playlist)
    gtk_widget_hide(area_playlist);
  if (caja_gtk)
    gtk_widget_show(caja_gtk);
  if (boton_skin)
    gtk_button_set_label(GTK_BUTTON(boton_skin), "Cambiar skin...");
  gtk_widget_queue_draw(area_moderna);
}

static void cb_cargar_moderna_dialogo(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Abrir skin moderna de Aria Player", GTK_WINDOW(ventana),
      GTK_FILE_CHOOSER_ACTION_OPEN,
      "Cancelar", GTK_RESPONSE_CANCEL, "Abrir", GTK_RESPONSE_ACCEPT, NULL);
  GtkFileFilter *f = gtk_file_filter_new();
  gtk_file_filter_set_name(f, "Skins modernas (.wal, .zip, skin.xml)");
  gtk_file_filter_add_pattern(f, "*.wal");
  gtk_file_filter_add_pattern(f, "*.WAL");
  gtk_file_filter_add_pattern(f, "*.zip");
  gtk_file_filter_add_pattern(f, "skin.xml");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), f);

  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *ruta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    moderno_aplicar(ruta);
    g_free(ruta);
  }
  gtk_widget_destroy(d);
}

/* ---------------- Convertir a otro formato (out_disk + enc_*) ---------------- */
static void cb_conversion_fin(GPid pid, gint estado, gpointer datos)
{
  g_spawn_close_pid(pid);
  gchar *destino = datos;
  if (estado == 0) {
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "Archivo creado:\n%s", destino);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
  } else {
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
        GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
        "No pude convertir el archivo. Revisa que el codificador esté instalado.");
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
  }
  g_free(destino);
}

static void cb_convertir(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  if (!uri_actual) {
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "Primero reproduce una canción.");
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    return;
  }

  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Convertir la pista actual", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_SAVE,
      "Cancelar", GTK_RESPONSE_CANCEL, "Convertir", GTK_RESPONSE_ACCEPT, NULL);

  gchar *base = g_path_get_basename(uri_actual);
  gchar *nombre = g_strdup_printf("%s.flac", base ? base : "audio");
  gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), nombre);
  g_free(nombre);
  g_free(base);
  gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);

  GtkFileFilter *f = gtk_file_filter_new();
  gtk_file_filter_set_name(f, "FLAC, WAV, OGG o MP3");
  gtk_file_filter_add_pattern(f, "*.flac");
  gtk_file_filter_add_pattern(f, "*.wav");
  gtk_file_filter_add_pattern(f, "*.ogg");
  gtk_file_filter_add_pattern(f, "*.mp3");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), f);

  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *destino = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    const char *enc = NULL;
    gchar *minus = g_ascii_strdown(destino, -1);
    if (g_str_has_suffix(minus, ".wav"))
      enc = "wavenc";
    else if (g_str_has_suffix(minus, ".ogg") || g_str_has_suffix(minus, ".oga"))
      enc = "vorbisenc ! oggmux";
    else if (g_str_has_suffix(minus, ".mp3"))
      enc = "lamemp3enc ! id3v2mux";
    else
      enc = "flacenc";
    g_free(minus);

    gchar *cita_uri = g_shell_quote(uri_actual);
    gchar *cita_dest = g_shell_quote(destino);
    gchar *pipeline = g_strdup_printf(
        "uridecodebin uri=%s ! audioconvert ! audioresample ! %s ! filesink location=%s",
        cita_uri, enc, cita_dest);
    gchar *argv[] = { "gst-launch-1.0", "-q", pipeline, NULL };
    GError *e = NULL;
    GPid pid = 0;
    if (g_spawn_async(NULL, argv, NULL,
                      G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL,
                      &pid, &e)) {
      g_child_watch_add(pid, cb_conversion_fin, g_strdup(destino));
    } else {
      GtkWidget *av = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
          GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "No pude lanzar gst-launch-1.0: %s",
          e ? e->message : "motivo desconocido");
      gtk_dialog_run(GTK_DIALOG(av));
      gtk_widget_destroy(av);
      if (e)
        g_error_free(e);
    }
    g_free(pipeline);
    g_free(cita_uri);
    g_free(cita_dest);
    g_free(destino);
  }
  gtk_widget_destroy(d);
}

static void mover_modulo(int id, int delta)
{
  if (id < 0 || id > 2 || !modulo_wrapper[id])
    return;
  GList *children = gtk_container_get_children(GTK_CONTAINER(caja_modulos));
  int idx = g_list_index(children, modulo_wrapper[id]);
  int nuevo = idx + delta;
  if (nuevo < 0)
    nuevo = 0;
  if (nuevo >= (int)g_list_length(children))
    nuevo = g_list_length(children) - 1;
  g_list_free(children);
  if (nuevo != idx)
    gtk_box_reorder_child(GTK_BOX(caja_modulos), modulo_wrapper[id], nuevo);
}

static void cb_modulo_subir(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  mover_modulo(modulo_menu_activo, -1);
}

static void cb_modulo_bajar(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  mover_modulo(modulo_menu_activo, 1);
}

static void menu_skin(GdkEventButton *ev)
{
  GtkWidget *m = gtk_menu_new();
  GtkWidget *i_subir = gtk_menu_item_new_with_label("Subir módulo");
  GtkWidget *i_bajar = gtk_menu_item_new_with_label("Bajar módulo");
  GtkWidget *i_sep0 = gtk_separator_menu_item_new();
  GtkWidget *i_audio = gtk_menu_item_new_with_label("Audio...");
  GtkWidget *i_eq = gtk_menu_item_new_with_label("Ecualizador (skin)...");
  GtkWidget *i_skin = gtk_menu_item_new_with_label("Cargar skin (.wsz)...");
  GtkWidget *i_moderna = gtk_menu_item_new_with_label("Cargar skin moderna (.wal)...");
  GtkWidget *i_quitar = gtk_menu_item_new_with_label("Quitar skin");
  GtkWidget *i_sep = gtk_separator_menu_item_new();
  GtkWidget *i_bib = gtk_menu_item_new_with_label("Media Library...");
  GtkWidget *i_vis = gtk_menu_item_new_with_label("Visualizaciones (AVS)...");
  GtkWidget *i_cd = gtk_menu_item_new_with_label("Reproducir CD de audio");
  GtkWidget *i_linea = gtk_menu_item_new_with_label("Entrada de línea (auxiliar)");
  GtkWidget *i_tx = gtk_menu_item_new_with_label("Transmitir (radio online)...");
  GtkWidget *i_guardar = gtk_menu_item_new_with_label("Guardar lista (.m3u)...");
  GtkWidget *i_abrir = gtk_menu_item_new_with_label("Abrir lista (.m3u)...");
  GtkWidget *i_arch = gtk_menu_item_new_with_label("Añadir archivos...");
  GtkWidget *i_carp = gtk_menu_item_new_with_label("Añadir carpeta...");
  GtkWidget *i_hist = gtk_menu_item_new_with_label("Historial...");
  GtkWidget *i_marcas = gtk_menu_item_new_with_label("Marcadores...");
  GtkWidget *i_marcar = gtk_menu_item_new_with_label("Marcar esta posición");
  GtkWidget *i_conv = gtk_menu_item_new_with_label("Convertir pista...");
  GtkWidget *i_milk = gtk_menu_item_new_with_label("Milkdrop...");
  GtkWidget *i_kara = gtk_menu_item_new_with_label("Karaoke / letra...");
  GtkWidget *i_karayt = gtk_menu_item_new_with_label("Karaoke desde YouTube...");
  GtkWidget *i_karaytia = gtk_menu_item_new_with_label("Karaoke IA (ARIA) desde YouTube...");
  GtkWidget *i_carat = gtk_menu_item_new_with_label("Carátula del álbum");
  GtkWidget *i_encolar = gtk_menu_item_new_with_label("Reproducir después");
  GtkWidget *i_compacto = gtk_menu_item_new_with_label("Modo compacto");
  GtkWidget *i_doble = gtk_menu_item_new_with_label("Tamaño doble");

  g_signal_connect(i_subir, "activate", G_CALLBACK(cb_modulo_subir), NULL);
  g_signal_connect(i_bajar, "activate", G_CALLBACK(cb_modulo_bajar), NULL);
  g_signal_connect(i_audio, "activate", G_CALLBACK(cb_audio_dialogo), NULL);
  g_signal_connect(i_eq, "activate", G_CALLBACK(cb_mostrar_eq), NULL);
  g_signal_connect(i_skin, "activate", G_CALLBACK(cb_cargar_skin_dialogo), NULL);
  g_signal_connect(i_moderna, "activate", G_CALLBACK(cb_cargar_moderna_dialogo), NULL);
  g_signal_connect(i_quitar, "activate", G_CALLBACK(cb_quitar_skin), NULL);
  g_signal_connect(i_bib, "activate", G_CALLBACK(cb_media_library), NULL);
  g_signal_connect(i_vis, "activate", G_CALLBACK(cb_visualizaciones), NULL);
  g_signal_connect(i_cd, "activate", G_CALLBACK(cb_reproducir_cd), NULL);
  g_signal_connect(i_linea, "activate", G_CALLBACK(cb_entrada_linea), NULL);
  g_signal_connect(i_tx, "activate", G_CALLBACK(cb_transmision), NULL);
  g_signal_connect(i_guardar, "activate", G_CALLBACK(guardar_lista), NULL);
  g_signal_connect(i_abrir, "activate", G_CALLBACK(abrir_lista), NULL);
  g_signal_connect(i_arch, "activate", G_CALLBACK(cb_agregar_archivos), NULL);
  g_signal_connect(i_carp, "activate", G_CALLBACK(cb_agregar_carpeta), NULL);
  g_signal_connect(i_hist, "activate", G_CALLBACK(cb_historial), NULL);
  g_signal_connect(i_marcas, "activate", G_CALLBACK(cb_marcas), NULL);
  g_signal_connect(i_marcar, "activate", G_CALLBACK(cb_marcar), NULL);
  g_signal_connect(i_conv, "activate", G_CALLBACK(cb_convertir), NULL);
  g_signal_connect(i_milk, "activate", G_CALLBACK(cb_milkdrop), NULL);
  g_signal_connect(i_kara, "activate", G_CALLBACK(mostrar_karaoke), NULL);
  g_signal_connect(i_karayt, "activate", G_CALLBACK(cb_karaoke_youtube), NULL);
  g_signal_connect(i_karaytia, "activate", G_CALLBACK(cb_karaoke_ia_youtube), NULL);
  g_signal_connect(i_carat, "activate", G_CALLBACK(mostrar_caratula), NULL);
  g_signal_connect(i_encolar, "activate", G_CALLBACK(cb_encolar), NULL);
  g_signal_connect(i_compacto, "activate",
                   G_CALLBACK(alternar_plegado), NULL);
  g_signal_connect(i_doble, "activate", G_CALLBACK(alternar_doble), NULL);

  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_subir);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_bajar);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_sep0);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_audio);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_eq);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_skin);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_moderna);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_quitar);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_bib);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_guardar);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_abrir);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_sep);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_arch);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_carp);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_hist);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_marcas);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_marcar);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_conv);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_milk);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_vis);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_cd);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_linea);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_tx);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_kara);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_karayt);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_karaytia);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_carat);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_encolar);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_compacto);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_doble);
  gtk_widget_show_all(m);
  GtkWidget *attach = area_skin;
  if (modulo_menu_activo == 1 && area_eq)
    attach = area_eq;
  else if (modulo_menu_activo == 2 && area_playlist)
    attach = area_playlist;
  gtk_menu_attach_to_widget(GTK_MENU(m), attach, NULL);
  gtk_menu_popup_at_pointer(GTK_MENU(m), (GdkEvent *)ev);
}

/* Modo compacto: deja solo la barra de título del reproductor */
static void alternar_plegado(void)
{
  if (!skin.activa || !area_skin)
    return;
  ventana_plegada = !ventana_plegada;
  if (ventana_plegada) {
    eq_estaba_visible = modulo_wrapper[1] &&
                        gtk_widget_get_visible(modulo_wrapper[1]);
    if (modulo_wrapper[1])
      gtk_widget_hide(modulo_wrapper[1]);
    if (modulo_wrapper[2])
      gtk_widget_hide(modulo_wrapper[2]);
    gtk_widget_set_size_request(area_skin, SKIN_ANCHO, 14);
    gtk_window_set_geometry_hints(GTK_WINDOW(ventana), NULL, NULL, 0);
    gtk_window_resize(GTK_WINDOW(ventana), SKIN_ANCHO + 20, 54);
  } else {
    if (modulo_wrapper[1] && eq_estaba_visible)
      gtk_widget_show(modulo_wrapper[1]);
    if (modulo_wrapper[2])
      gtk_widget_show(modulo_wrapper[2]);
    ventana_ajustar_tamano();
  }
  gtk_widget_queue_draw(area_skin);
}

/* Tamaño doble (2x) de toda la ventana, con píxeles nítidos */
static void alternar_doble(void)
{
  if (!skin.activa)
    return;
  tamano_doble = !tamano_doble;
  ui_escala = tamano_doble ? 2.0 : 1.0;
  ventana_ajustar_tamano();
  gtk_widget_queue_draw(area_skin);
  if (area_playlist)
    gtk_widget_queue_draw(area_playlist);
  if (area_eq)
    gtk_widget_queue_draw(area_eq);
}

static gboolean cb_skin_press(GtkWidget *w, GdkEventButton *ev, gpointer datos)
{
  (void)datos;

  if (ev->button == 3) {
    modulo_menu_activo = 0;
    menu_skin(ev);
    return TRUE;
  }
  if (ev->button != 1)
    return FALSE;

  gdouble bruto_x = ev->x, bruto_y = ev->y;
  GdkEventButton local = *ev;
  local.x = ev->x / ui_escala;
  local.y = ev->y / ui_escala;
  ev = &local;

  /* Barra de título dibujada: botones y arrastre de la ventana */
  if (ev->y < 14) {
    if (ev->type == GDK_2BUTTON_PRESS && ev->x >= 15 && ev->x < 244) {
      alternar_plegado();
      return TRUE;
    }
    if (ev->x >= 254 && ev->x < 263) {
      alternar_plegado();
      return TRUE;
    }
    if (ev->x >= 264 && ev->x < 273) {
      gtk_widget_destroy(ventana);
      return TRUE;
    }
    if (ev->x >= 244 && ev->x < 253) {
      gtk_window_iconify(GTK_WINDOW(ventana));
      return TRUE;
    }
    if (ev->x >= 6 && ev->x < 15) {
      menu_skin(ev);
      return TRUE;
    }
    gtk_window_begin_move_drag(GTK_WINDOW(ventana), ev->button,
                               (gint)ev->x_root, (gint)ev->y_root, ev->time);
    return TRUE;
  }

  /* Borde derecho: estirar la ventana */
  if (borde_redimension(w, bruto_x, bruto_y, ev, FALSE))
    return TRUE;

  /* Botón EQ de la ventana principal (posiciones de Webamp) */
  if (ev->x >= 219 && ev->x < 242 && ev->y >= 58 && ev->y < 70) {
    cb_mostrar_eq(NULL, NULL);
    return TRUE;
  }

  /* SHUFFLE y REPEAT */
  if (ev->y >= 89 && ev->y < 104) {
    if (ev->x >= 164 && ev->x < 211 && b_aleatorio) {
      gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b_aleatorio),
                                   !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b_aleatorio)));
      return TRUE;
    }
    if (ev->x >= 210 && ev->x < 238 && b_repetir) {
      gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b_repetir),
                                   !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b_repetir)));
      return TRUE;
    }
  }

  if (zona_tiene(&Z_POS, ev->x, ev->y)) {
    skin_arrastre_pos = TRUE;
    skin_buscar_pos(ev->x);
    return TRUE;
  }
  if (zona_tiene(&Z_VOL, ev->x, ev->y)) {
    skin_arrastre_vol = TRUE;
    skin_cambiar_volumen(ev->x);
    return TRUE;
  }

  const Zona *zonas[5] = {&Z_PREV, &Z_PLAY, &Z_PAUSE, &Z_STOP, &Z_NEXT};
  for (int i = 0; i < 5; i++) {
    if (zona_tiene(zonas[i], ev->x, ev->y)) {
      skin_boton = i;
      skin_refrescar();
      return TRUE;
    }
  }
  return FALSE;
}

static gboolean cb_skin_release(GtkWidget *w, GdkEventButton *ev, gpointer datos)
{
  (void)w;
  (void)datos;

  if (ev->button != 1)
    return FALSE;

  GdkEventButton local = *ev;
  local.x = ev->x / ui_escala;
  local.y = ev->y / ui_escala;
  ev = &local;

  if (skin_boton >= 0) {
    int b = skin_boton;
    skin_boton = -1;
    skin_refrescar();
    const Zona *zonas[5] = {&Z_PREV, &Z_PLAY, &Z_PAUSE, &Z_STOP, &Z_NEXT};
    if (zona_tiene(zonas[b], ev->x, ev->y)) {
      switch (b) {
        case 0: cb_anterior(NULL, NULL); break;
        case 1: cb_play_pausa(NULL, NULL); break;
        case 2:
          if (playbin && fn_set_state && reproduciendo) {
            fn_set_state(playbin, GST_STATE_PAUSED);
            reproduciendo = FALSE;
          }
          break;
        case 3: cb_parar(NULL, NULL); break;
        case 4: cb_siguiente(NULL, NULL); break;
      }
    }
    skin_refrescar();
  }

  skin_arrastre_pos = FALSE;
  skin_arrastre_vol = FALSE;
  return FALSE;
}

static gboolean cb_skin_motion(GtkWidget *w, GdkEventMotion *ev, gpointer datos)
{
  (void)w;
  (void)datos;

  gdouble x = ev->x / ui_escala;
  if (skin_arrastre_pos && (ev->state & GDK_BUTTON1_MASK))
    skin_buscar_pos(x);
  else if (skin_arrastre_vol && (ev->state & GDK_BUTTON1_MASK))
    skin_cambiar_volumen(x);
  return FALSE;
}

/* La ventana con skin conserva la forma 275x302 al estirarla. */
static int alto_base_modulos(void)
{
  int h = SKIN_ALTO + PL_ALTO;
  if (modulo_wrapper[1] && gtk_widget_get_visible(modulo_wrapper[1]))
    h += EQ_ALTO;
  return h;
}

/* La ventana con skin tiene tamaño fijo (1x o 2x) para no deformar los BMP */
static void fijar_relacion_aspecto(gboolean activa)
{
  GdkGeometry g;
  memset(&g, 0, sizeof(g));
  if (activa) {
    int s = ui_escala < 1.5 ? 1 : 2;
    int alto = alto_base_modulos();
    g.min_width = SKIN_ANCHO * s;
    g.min_height = alto * s;
    g.max_width = g.min_width;
    g.max_height = g.min_height;
    gtk_window_set_geometry_hints(GTK_WINDOW(ventana), NULL, &g,
                                  GDK_HINT_MIN_SIZE | GDK_HINT_MAX_SIZE);
  } else {
    gtk_window_set_geometry_hints(GTK_WINDOW(ventana), NULL, &g, 0);
  }
}

static void actualizar_tamano_modulos(void)
{
  int s = ui_escala < 1.5 ? 1 : 2;
  if (area_skin)
    gtk_widget_set_size_request(area_skin, SKIN_ANCHO * s, SKIN_ALTO * s);
  if (area_playlist)
    gtk_widget_set_size_request(area_playlist, PL_ANCHO * s, PL_ALTO * s);
  if (area_eq)
    gtk_widget_set_size_request(area_eq, EQ_ANCHO * s, EQ_ALTO * s);
}

static void ventana_ajustar_tamano(void)
{
  int s = ui_escala < 1.5 ? 1 : 2;
  actualizar_tamano_modulos();
  fijar_relacion_aspecto(TRUE);
  gtk_window_resize(GTK_WINDOW(ventana), SKIN_ANCHO * s,
                    alto_base_modulos() * s);
}

static void skin_aplicar(const char *ruta)
{
  gchar *error = NULL;
  if (!skin_cargar(ruta, &error)) {
    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(ventana), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
        "No pude abrir la skin: %s", error ? error : "motivo desconocido");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    g_free(error);
    return;
  }
  if (modulo_wrapper[0]) gtk_widget_show(modulo_wrapper[0]);
  gtk_widget_show(area_skin);
  gtk_widget_hide(caja_normal);
  gtk_window_set_decorated(GTK_WINDOW(ventana), FALSE);
  gtk_container_set_border_width(GTK_CONTAINER(ventana), 0);
  if (caja_gtk)
    gtk_widget_hide(caja_gtk);
  if (modulo_wrapper[2]) gtk_widget_show(modulo_wrapper[2]);
  if (area_playlist)
    gtk_widget_show(area_playlist);
  if (area_moderna)
    gtk_widget_hide(area_moderna);
  /* Sin separación entre las dos mitades: la ventana mide 275x302 y crece igual */
  if (caja_principal)
    gtk_box_set_spacing(GTK_BOX(caja_principal), 0);
  ui_escala = 2.0;
  tamano_doble = TRUE;
  ventana_ajustar_tamano();
  if (moderna) {
    moderno_liberar(moderna);
    moderna = NULL;
  }
  if (boton_skin)
    gtk_button_set_label(GTK_BUTTON(boton_skin), "Cambiar skin...");
  skin_poner_colores();
  skin_refrescar();
  if (area_eq)
    gtk_widget_queue_draw(area_eq);
}

static void cb_cargar_skin_dialogo(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Abrir skin de Aria Player", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_OPEN,
      "Cancelar", GTK_RESPONSE_CANCEL, "Abrir", GTK_RESPONSE_ACCEPT, NULL);

  GtkFileFilter *f = gtk_file_filter_new();
  gtk_file_filter_set_name(f, "Skins de Aria Player (.wsz, .zip)");
  gtk_file_filter_add_pattern(f, "*.wsz");
  gtk_file_filter_add_pattern(f, "*.WSZ");
  gtk_file_filter_add_pattern(f, "*.zip");
  gtk_file_filter_add_pattern(f, "*.ZIP");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), f);

  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *ruta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    gtk_widget_destroy(d);
    skin_aplicar(ruta);
    g_free(ruta);
    return;
  }
  gtk_widget_destroy(d);
}

static void cb_quitar_skin(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  skin_liberar();
  if (modulo_wrapper[0]) gtk_widget_hide(modulo_wrapper[0]);
  gtk_widget_hide(area_skin);
  gtk_widget_show(caja_normal);
  gtk_window_set_decorated(GTK_WINDOW(ventana), TRUE);
  if (caja_gtk)
    gtk_widget_show(caja_gtk);
  if (modulo_wrapper[2]) gtk_widget_hide(modulo_wrapper[2]);
  if (area_playlist)
    gtk_widget_hide(area_playlist);
  if (area_moderna)
    gtk_widget_hide(area_moderna);
  ui_escala = 1.0;
  tamano_doble = FALSE;
  fijar_relacion_aspecto(FALSE);
  if (caja_principal)
    gtk_box_set_spacing(GTK_BOX(caja_principal), 8);
  gtk_window_resize(GTK_WINDOW(ventana), 420, 620);
  if (moderna) {
    moderno_liberar(moderna);
    moderna = NULL;
  }
  if (boton_skin)
    gtk_button_set_label(GTK_BUTTON(boton_skin), "Cargar skin .wsz...");
  skin_poner_colores();
}

/* ---------------- Interfaz normal ---------------- */
static gchar *sondeo_duracion(const char *uri)
{
  if (!fn_parse_launch || !fn_set_state || !fn_query_duration)
    return g_strdup("");
  GstElement *p = fn_parse_launch(g_strdup_printf("playbin uri=%s", uri), NULL);
  if (!p) return g_strdup("");
  fn_set_state(p, GST_STATE_PAUSED);
  g_usleep(300000);
  gint64 dur = 0;
  fn_query_duration(p, GST_FORMAT_TIME, &dur);
  fn_set_state(p, GST_STATE_NULL);
  g_object_unref(p);
  if (dur <= 0) return g_strdup("");
  gint s = (gint)(dur / 1000000000LL);
  return g_strdup_printf("%d:%02d", s / 60, s % 60);
}

static void agregar_ruta(const char *ruta)
{
  if (!es_audio(ruta))
    return;

  /* Las rutas relativas de la línea de órdenes se vuelven absolutas */
  gchar *absoluta = g_canonicalize_filename(ruta, NULL);
  gchar *uri = g_filename_to_uri(absoluta, NULL, NULL);
  g_free(absoluta);
  if (!uri)
    return;

  gchar *base = g_path_get_basename(ruta);
  Etiquetas *et = leer_etiquetas(ruta);
  const char *titulo = (et && et->titulo && *et->titulo) ? et->titulo : base;
  const char *artista = (et && et->artista) ? et->artista : "";
  gchar *texto_busqueda = g_strdup_printf("%s %s", artista, titulo);
  gchar *minus = g_ascii_strdown(texto_busqueda, -1);
  GtkTreeIter it;

  gtk_list_store_append(modelo, &it);
  gchar *dur = sondeo_duracion(uri);
  gtk_list_store_set(modelo, &it, COL_TITULO, titulo, COL_URI, uri,
                     COL_BUSQUEDA, minus, COL_DURACION, dur,
                     COL_ARTISTA, artista, -1);
  g_free(dur);

  etiquetas_liberar(et);
  g_free(texto_busqueda);
  g_free(uri);
  g_free(base);
  g_free(minus);
}

static gboolean url_es_youtube(const char *u)
{
  return u && (strstr(u, "youtube.com") || strstr(u, "youtu.be"));
}

static void agregar_url(const char *url, const char *titulo, gboolean empezar)
{
  if (!url || !*url)
    return;
  gchar *minus = g_ascii_strdown(url, -1);
  GtkTreeIter it;
  gtk_list_store_append(modelo, &it);
  gtk_list_store_set(modelo, &it, COL_TITULO,
                     (titulo && *titulo) ? titulo : url,
                     COL_URI, url, COL_BUSQUEDA, minus, -1);
  g_free(minus);
  if (area_playlist)
    gtk_widget_queue_draw(area_playlist);
  if (empezar)
    reproducir_uri(url, (titulo && *titulo) ? titulo : url);
}

/* Aviso sencillo, sin bloquear la ventana principal */
static void aviso(const char *texto)
{
  GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
                                        GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "%s",
                                        texto);
  gtk_dialog_run(GTK_DIALOG(d));
  gtk_widget_destroy(d);
}

/* Deja la dirección escrita como URL completa (http://... o file://...) */
static gchar *normalizar_url(const char *texto)
{
  gchar *limpio = g_strdup(texto);
  g_strstrip(limpio);
  gchar *u = g_uri_escape_string(limpio, ":/?#[]@!$&'()*+,;=%~", TRUE);
  g_free(limpio);

  if (strstr(u, "://") || g_str_has_prefix(u, "mms:") ||
      g_str_has_prefix(u, "rtsp:") || g_str_has_prefix(u, "icy:"))
    return u;

  if (g_file_test(u, G_FILE_TEST_IS_REGULAR)) {
    gchar *uri = g_filename_to_uri(u, NULL, NULL);
    g_free(u);
    return uri;
  }

  gchar *con_esquema = g_strconcat("http://", u, NULL);
  g_free(u);
  return con_esquema;
}

/* Ejecutable de yt-dlp: en el PATH o junto al programa */
static gchar *ruta_ytdlp(void)
{
  gchar *en_path = g_find_program_in_path("yt-dlp");
  if (en_path)
    return en_path;

  GError *e = NULL;
  gchar *exe = g_file_read_link("/proc/self/exe", &e);
  if (e)
    g_error_free(e);
  gchar *ruta = NULL;
  if (exe) {
    gchar *dir = g_path_get_dirname(exe);
    gchar *prueba = g_build_filename(dir, "yt-dlp", NULL);
    if (g_file_test(prueba, G_FILE_TEST_IS_EXECUTABLE))
      ruta = prueba;
    else
      g_free(prueba);
    g_free(dir);
    g_free(exe);
  }
  return ruta;
}

/* Añade una URL y la reproduce. Si es de YouTube, pide el enlace de audio a yt-dlp. */
static void anadir_url(const char *texto)
{
  if (!texto || !*texto)
    return;
  gchar *limpio = g_strdup(texto);
  g_strstrip(limpio);
  if (!*limpio) {
    g_free(limpio);
    return;
  }

  if (!url_es_youtube(limpio)) {
    gchar *u = normalizar_url(limpio);
    agregar_url(u, limpio, TRUE);
    g_free(u);
    g_free(limpio);
    return;
  }

  gchar *programa = ruta_ytdlp();
  if (!programa) {
    aviso("Para YouTube hace falta yt-dlp.\n\n"
          "El archivo «yt-dlp» debe estar en la carpeta del programa."
          " También puedes instalarlo con: sudo apt install yt-dlp");
    g_free(limpio);
    return;
  }

  gchar *q = g_shell_quote(limpio);
  gchar *qp = g_shell_quote(programa);
  gchar *cmd = g_strdup_printf("%s -g -f bestaudio/best --no-playlist %s", qp, q);
  gchar *salida = NULL, *errores = NULL;
  gint estado = -1;
  gboolean ok = g_spawn_command_line_sync(cmd, &salida, &errores, &estado, NULL);
  g_free(cmd);
  g_free(q);
  g_free(qp);
  g_free(programa);

  if (ok && g_spawn_check_exit_status(estado, NULL) && salida && *salida) {
    gchar *nl = strchr(salida, '\n');
    if (nl)
      *nl = '\0';
    g_strstrip(salida);
    agregar_url(salida, limpio, TRUE);
  } else {
    gchar *msg = NULL;
    if (errores && *errores) {
      gchar *nl = strchr(errores, '\n');
      if (nl)
        *nl = '\0';
      g_strstrip(errores);
      msg = g_strdup_printf("yt-dlp no pudo obtener el audio:\n\n%s", errores);
    } else {
      msg = g_strdup("yt-dlp no pudo obtener el audio de esa dirección.");
    }
    aviso(msg);
    g_free(msg);
  }
  g_free(salida);
  g_free(errores);
  g_free(limpio);
}

static void cb_agregar_url_dialogo(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Añadir URL o radio", GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
      "Cancelar", GTK_RESPONSE_CANCEL, "Añadir", GTK_RESPONSE_ACCEPT, NULL);
  GtkWidget *ent = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(ent),
                                 "https://radio... / https://youtube.com/...");
  GtkWidget *caja = gtk_dialog_get_content_area(GTK_DIALOG(d));
  gtk_box_pack_start(GTK_BOX(caja), ent, FALSE, FALSE, 8);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const gchar *t = gtk_entry_get_text(GTK_ENTRY(ent));
    if (t && *t)
      anadir_url(t);
  }
  gtk_widget_destroy(d);
}

/* ---------------- Karaoke desde YouTube ---------------- */
static gchar *karaoke_dir_actual = NULL;

static gchar *carpeta_karaoke(void)
{
  gchar *dir = g_build_filename(g_get_user_data_dir(), "aria_player",
                                "karaoke", NULL);
  g_mkdir_with_parents(dir, 0755);
  return dir;
}

static gchar *buscar_demucs(void)
{
  gchar *p = g_find_program_in_path("demucs");
  if (p)
    return p;
  gchar *alt = g_build_filename(g_get_user_data_dir(), "aria_player",
                                "venv", "bin", "demucs", NULL);
  if (g_file_test(alt, G_FILE_TEST_IS_EXECUTABLE))
    return alt;
  g_free(alt);
  return NULL;
}

static gchar *carpeta_modelos(void)
{
  gchar *dir = g_build_filename(g_get_user_data_dir(), "aria_player",
                                "modelos", NULL);
  g_mkdir_with_parents(dir, 0755);
  return dir;
}

static gchar *buscar_audio_sep(void)
{
  gchar *p = g_find_program_in_path("audio-separator");
  if (p)
    return p;
  gchar *alt = g_build_filename(g_get_user_data_dir(), "aria_player",
                                "venv", "bin", "audio-separator", NULL);
  if (g_file_test(alt, G_FILE_TEST_IS_EXECUTABLE))
    return alt;
  g_free(alt);
  return NULL;
}

static gchar *buscar_ffmpeg(void)
{
  gchar *p = g_find_program_in_path("ffmpeg");
  if (p)
    return p;
  gchar *alt = g_build_filename(g_get_home_dir(), ".local", "bin", "ffmpeg", NULL);
  if (g_file_test(alt, G_FILE_TEST_IS_EXECUTABLE))
    return alt;
  g_free(alt);
  return NULL;
}

/* Quita las etiquetas <...> y los caracteres escapados del texto VTT */
static gchar *limpiar_texto_vtt(const char *t)
{
  GString *s = g_string_new(NULL);
  gboolean dentro = FALSE;
  for (const char *p = t; *p; p++) {
    if (*p == '<') {
      dentro = TRUE;
      continue;
    }
    if (*p == '>') {
      dentro = FALSE;
      continue;
    }
    if (!dentro)
      g_string_append_c(s, *p);
  }
  gchar *r = g_string_free(s, FALSE);
  gchar *a = r;
  GString *out = g_string_new(NULL);
  while (*a) {
    if (g_str_has_prefix(a, "&amp;")) { g_string_append_c(out, '&'); a += 5; }
    else if (g_str_has_prefix(a, "&lt;")) { g_string_append_c(out, '<'); a += 4; }
    else if (g_str_has_prefix(a, "&gt;")) { g_string_append_c(out, '>'); a += 4; }
    else if (g_str_has_prefix(a, "&quot;")) { g_string_append_c(out, '"'); a += 6; }
    else if (g_str_has_prefix(a, "&#39;")) { g_string_append_c(out, '\''); a += 5; }
    else { g_string_append_c(out, *a); a++; }
  }
  g_free(r);
  gchar *fin = g_strstrip(g_string_free(out, FALSE));
  return fin;
}

static gboolean vtt_tiempo(const char *t, gint64 *ns)
{
  int h = 0, m = 0, s = 0, ms = 0;
  int n = sscanf(t, "%d:%d:%d.%d", &h, &m, &s, &ms);
  if (n < 3) {
    h = 0;
    n = sscanf(t, "%d:%d.%d", &m, &s, &ms);
    if (n < 2)
      return FALSE;
  }
  gint64 total_ms = ((gint64)h * 3600 + m * 60 + s) * 1000 + ms;
  *ns = total_ms * GST_SECOND / 1000;
  return TRUE;
}

/* Convierte los subtítulos .vtt en una letra .lrc sincronizada */
static void vtt_a_lrc(const char *vtt, const char *lrc)
{
  gchar *cont = NULL;
  gsize largo = 0;
  if (!g_file_get_contents(vtt, &cont, &largo, NULL))
    return;
  gchar **lineas = g_strsplit(cont, "\n", -1);
  GString *out = g_string_new(NULL);
  gchar *ultimo = NULL;

  for (int i = 0; lineas[i]; i++) {
    gchar *l = g_strstrip(lineas[i]);
    if (!strstr(l, "-->"))
      continue;
    gchar *flecha = strstr(l, "-->");
    *flecha = '\0';
    gint64 t = 0;
    if (!vtt_tiempo(g_strstrip(l), &t))
      continue;

    GString *txt = g_string_new(NULL);
    int j = i + 1;
    for (; lineas[j]; j++) {
      gchar *lj = g_strstrip(lineas[j]);
      if (!*lj)
        break;
      if (strstr(lj, "-->")) {
        j--;
        break;
      }
      gchar *limpio = limpiar_texto_vtt(lj);
      if (*limpio) {
        if (txt->len)
          g_string_append_c(txt, ' ');
        g_string_append(txt, limpio);
      }
      g_free(limpio);
    }
    i = j;

    gchar *texto = g_strstrip(g_string_free(txt, FALSE));
    if (*texto && g_strcmp0(texto, ultimo) != 0) {
      gint64 seg = t / GST_SECOND;
      gint cs = (gint)((t % GST_SECOND) / (GST_SECOND / 100));
      g_string_append_printf(out, "[%02" G_GINT64_FORMAT ":%02d.%02d]%s\n",
                             seg / 60, (int)(seg % 60), cs, texto);
      g_free(ultimo);
      ultimo = g_strdup(texto);
    }
    g_free(texto);
  }

  g_free(ultimo);
  g_strfreev(lineas);
  g_free(cont);
  g_file_set_contents(lrc, out->str, out->len, NULL);
  g_string_free(out, TRUE);
}

static void terminar_karaoke(GPid pid, gint estado, gpointer datos)
{
  (void)datos;
  g_spawn_close_pid(pid);
  gchar *dir = karaoke_dir_actual;
  karaoke_dir_actual = NULL;
  if (!dir)
    return;

  gboolean fallo = !g_spawn_check_exit_status(estado, NULL);

  gchar *audio = NULL, *vtt = NULL;
  GDir *d = g_dir_open(dir, 0, NULL);
  if (d) {
    const gchar *n;
    while ((n = g_dir_read_name(d)) != NULL) {
      if (g_str_has_suffix(n, "_karaoke.m4a")) {
        g_free(audio);
        audio = g_build_filename(dir, n, NULL);
      } else if (g_str_has_suffix(n, ".vtt")) {
        g_free(vtt);
        vtt = g_build_filename(dir, n, NULL);
      }
    }
    g_dir_close(d);
  }

  if (audio && vtt) {
    gchar *lrc = g_strdup(audio);
    gchar *punto = strrchr(lrc, '.');
    if (punto)
      *punto = '\0';
    gchar *con_lrc = g_strconcat(lrc, ".lrc", NULL);
    vtt_a_lrc(vtt, con_lrc);
    g_free(con_lrc);
    g_free(lrc);
  }

  if (audio) {
    gchar *uri = g_filename_to_uri(audio, NULL, NULL);
    gchar *base = g_path_get_basename(audio);
    if (uri) {
      agregar_ruta(audio);
      reproducir_uri(uri, base);
      mostrar_karaoke(NULL, NULL);
      g_free(uri);
    }
    g_free(base);
  } else if (fallo) {
    aviso("No pude crear el karaoke.\n\n"
          "Mira «registro.txt» en la carpeta de karaoke.\n"
          "Puede faltar yt-dlp, ffmpeg o conexión a Internet.");
  } else {
    aviso("La descarga terminó, pero no encontré el archivo de audio.");
  }

  g_free(audio);
  g_free(vtt);
  g_free(dir);
}

static void descargar_karaoke(const char *url)
{
  if (karaoke_dir_actual) {
    aviso("Ya hay un karaoke en preparación. Espera a que termine.");
    return;
  }
  gchar *ytdlp = ruta_ytdlp();
  if (!ytdlp) {
    aviso("Para YouTube hace falta yt-dlp.\n\n"
          "El archivo «yt-dlp» debe estar en la carpeta del programa.");
    return;
  }
  gchar *ffmpeg = buscar_ffmpeg();
  if (!ffmpeg) {
    aviso("Para quitar la voz hace falta ffmpeg.\n\n"
          "Instálalo con: sudo apt install ffmpeg");
    g_free(ytdlp);
    return;
  }
  gchar *demucs = buscar_demucs();
  gchar *asep = demucs ? NULL : buscar_audio_sep();

  gchar *raiz = carpeta_karaoke();
  gchar *sello = g_strdup_printf("%" G_GINT64_FORMAT, g_get_real_time());
  gchar *dir = g_build_filename(raiz, sello, NULL);
  g_mkdir_with_parents(dir, 0755);
  g_free(sello);
  g_free(raiz);

  gchar *qdir = g_shell_quote(dir);
  gchar *qyt = g_shell_quote(ytdlp);
  gchar *qurl = g_shell_quote(url);
  gchar *qff = g_shell_quote(ffmpeg);
  gchar *ffdir = g_path_get_dirname(ffmpeg);
  gchar *qffdir = g_shell_quote(ffdir);

  gchar *cmd;
  if (demucs) {
    gchar *qdem = g_shell_quote(demucs);
    cmd = g_strdup_printf(
        "cd %s && %s --no-playlist --write-auto-subs --ignore-errors "
        "--sub-langs 'es,en' --convert-subs vtt "
        "--ffmpeg-location %s -f 'bestaudio/best' "
        "-o '%%(title)s.%%(ext)s' --no-mtime %s > registro.txt 2>&1 ; "
        "f=$(ls -1 *.m4a *.webm *.opus *.mp3 *.ogg 2>/dev/null | head -1) && "
        "[ -n \"$f\" ] && %s --two-stems=vocals -n htdemucs "
        "-o separado \"$f\" >> registro.txt 2>&1 && "
        "inst=$(find separado -name no_vocals.wav | head -1) && "
        "[ -n \"$inst\" ] && %s -y -i \"$inst\" -c:a aac -b:a 192k "
        "\"${f%%.*}_karaoke.m4a\" >> registro.txt 2>&1",
        qdir, qyt, qffdir, qurl, qdem, qff);
    g_free(qdem);
  } else if (asep) {
    gchar *qasep = g_shell_quote(asep);
    gchar *modelos = carpeta_modelos();
    gchar *qmodelos = g_shell_quote(modelos);
    cmd = g_strdup_printf(
        "cd %s && %s --no-playlist --write-auto-subs --ignore-errors "
        "--sub-langs 'es,en' --convert-subs vtt "
        "--ffmpeg-location %s -f 'bestaudio/best' "
        "-o '%%(title)s.%%(ext)s' --no-mtime %s > registro.txt 2>&1 ; "
        "f=$(ls -1 *.m4a *.webm *.opus *.mp3 *.ogg 2>/dev/null | head -1) && "
        "[ -n \"$f\" ] && %s -y -i \"$f\" entrada.wav "
        ">> registro.txt 2>&1 && %s entrada.wav "
        "-m UVR-MDX-NET-Inst_HQ_3.onnx --model_file_dir %s "
        "--output_dir separado --output_format WAV "
        "--single_stem Instrumental >> registro.txt 2>&1 && "
        "inst=$(find separado -iname '*Instrumental*.wav' | head -1) && "
        "[ -n \"$inst\" ] && %s -y -i \"$inst\" -c:a aac -b:a 192k "
        "\"${f%%.*}_karaoke.m4a\" >> registro.txt 2>&1",
        qdir, qyt, qffdir, qurl, qff, qasep, qmodelos, qff);
    g_free(qasep);
    g_free(modelos);
    g_free(qmodelos);
  } else {
    cmd = g_strdup_printf(
        "cd %s && %s --no-playlist --write-auto-subs --ignore-errors "
        "--sub-langs 'es,en' --convert-subs vtt "
        "--ffmpeg-location %s -f 'bestaudio/best' "
        "-o '%%(title)s.%%(ext)s' --no-mtime %s > registro.txt 2>&1 ; "
        "f=$(ls -1 *.m4a *.webm *.opus *.mp3 *.ogg 2>/dev/null | head -1) && "
        "[ -n \"$f\" ] && out=\"${f%%.*}_karaoke.m4a\" && "
        "%s -y -i \"$f\" -af \"pan=stereo|c0=0.5*c0-0.5*c1|c1=0.5*c1-0.5*c0\" "
        "-c:a aac -b:a 192k \"$out\" >> registro.txt 2>&1 ; "
        "dif=$(%s -hide_banner -i \"$out\" -af volumedetect -f null - 2>&1 | "
        "grep mean_volume | grep -o -- '-[0-9.]*' | head -1) ; "
        "if [ -z \"$dif\" ] || awk \"BEGIN{exit !($dif <= -45)}\"; then "
        "%s -y -i \"$f\" -af \"equalizer=f=1000:t=q:w=1.2:g=-12,"
        "equalizer=f=2500:t=q:w=1.2:g=-8\" -c:a aac -b:a 192k \"$out\" "
        ">> registro.txt 2>&1; fi",
        qdir, qyt, qffdir, qurl, qff, qff, qff);
  }

  gchar *argv[] = {"/bin/sh", "-c", cmd, NULL};
  GPid pid = 0;
  GError *e = NULL;
  gboolean ok = g_spawn_async(dir, argv, NULL,
                              G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH,
                              NULL, NULL, &pid, &e);
  if (!ok) {
    gchar *msg = g_strdup_printf("No pude iniciar la descarga:\n\n%s",
                                 e ? e->message : "error");
    aviso(msg);
    g_free(msg);
    if (e)
      g_error_free(e);
  } else {
    karaoke_dir_actual = g_strdup(dir);
    gtk_label_set_text(GTK_LABEL(etiqueta_pista),
                       "Preparando karaoke con IA... (separa la voz)");
    g_child_watch_add(pid, terminar_karaoke, NULL);
  }

  g_free(cmd);
  g_free(qdir);
  g_free(qyt);
  g_free(qurl);
  g_free(qff);
  g_free(qffdir);
  g_free(ffdir);
  g_free(ytdlp);
  g_free(ffmpeg);
  g_free(demucs);
  g_free(asep);
  g_free(dir);
}

static void terminar_karaoke_ia(GPid pid, gint estado, gpointer datos)
{
  (void)datos;
  g_spawn_close_pid(pid);
  gchar *dir = karaoke_dir_actual;
  karaoke_dir_actual = NULL;
  if (!dir)
    return;

  gchar *resultado = NULL;
  gchar *ruta_res = g_build_filename(dir, "resultado.txt", NULL);
  if (g_file_test(ruta_res, G_FILE_TEST_IS_REGULAR)) {
    gchar *cont = NULL;
    gsize largo = 0;
    if (g_file_get_contents(ruta_res, &cont, &largo, NULL) && cont) {
      resultado = g_strdup(g_strstrip(cont));
      g_free(cont);
    }
  }
  g_free(ruta_res);

  if (resultado && *resultado && g_file_test(resultado, G_FILE_TEST_IS_REGULAR)) {
    gchar *uri = g_filename_to_uri(resultado, NULL, NULL);
    gchar *base = g_path_get_basename(resultado);
    if (uri) {
      agregar_ruta(resultado);
      reproducir_uri(uri, base);
      cargar_letra(uri);
      mostrar_karaoke(NULL, NULL);
      g_free(uri);
    }
    g_free(base);
  } else if (!g_spawn_check_exit_status(estado, NULL)) {
    aviso("No pude crear el karaoke con IA.\n\n"
          "Mira «registro.txt» en la carpeta de karaoke.\n"
          "Puede faltar el entorno (ejecuta instalar_karaoke.sh).");
  } else {
    aviso("El proceso terminó, pero no encontré el archivo resultante.");
  }

  g_free(resultado);
  g_free(dir);
}

static void descargar_karaoke_ia(const char *url)
{
  if (karaoke_dir_actual) {
    aviso("Ya hay un karaoke en preparación. Espera a que termine.");
    return;
  }
  gchar *python = g_find_program_in_path("python3");
  /* Buscar el python del venv */
  gchar *venv_py = g_build_filename(g_get_user_data_dir(), "aria_player",
                                    "venv", "bin", "python", NULL);
  if (g_file_test(venv_py, G_FILE_TEST_IS_EXECUTABLE)) {
    g_free(python);
    python = g_strdup(venv_py);
  }
  g_free(venv_py);

  gchar *script = NULL;
  /* Buscar karaoke_aria.py */
  gchar *cand1 = g_build_filename(g_get_user_data_dir(), "aria_player",
                                  "karaoke_aria.py", NULL);
  gchar *cand2 = g_build_filename(g_get_current_dir(), "karaoke_aria.py", NULL);
  if (g_file_test(cand1, G_FILE_TEST_IS_REGULAR))
    script = g_strdup(cand1);
  else if (g_file_test(cand2, G_FILE_TEST_IS_REGULAR))
    script = g_strdup(cand2);
  g_free(cand1);
  g_free(cand2);

  if (!script) {
    aviso("No encontré karaoke_aria.py.\n\nEjecuta instalar_karaoke.sh.");
    g_free(python);
    return;
  }
  if (!python) {
    aviso("No encontré python3.");
    g_free(script);
    return;
  }

  gchar *raiz = carpeta_karaoke();
  gchar *sello = g_strdup_printf("%" G_GINT64_FORMAT, g_get_real_time());
  gchar *dir = g_build_filename(raiz, sello, NULL);
  g_mkdir_with_parents(dir, 0755);
  g_free(sello);
  g_free(raiz);

  gchar *qpython = g_shell_quote(python);
  gchar *qscript = g_shell_quote(script);
  gchar *qurl = g_shell_quote(url);
  gchar *qdir = g_shell_quote(dir);

  gchar *cmd = g_strdup_printf(
      "%s %s --url %s --salida %s > registro.txt 2>&1",
      qpython, qscript, qurl, qdir);

  gchar *argv[] = {"/bin/sh", "-c", cmd, NULL};
  GPid pid = 0;
  GError *e = NULL;
  gboolean ok = g_spawn_async(dir, argv, NULL,
                              G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH,
                              NULL, NULL, &pid, &e);
  if (!ok) {
    gchar *msg = g_strdup_printf("No pude iniciar el karaoke con IA:\n\n%s",
                                 e ? e->message : "error");
    aviso(msg);
    g_free(msg);
    if (e)
      g_error_free(e);
  } else {
    karaoke_dir_actual = g_strdup(dir);
    gtk_label_set_text(GTK_LABEL(etiqueta_pista),
                       "Preparando karaoke con IA (ARIA)...");
    g_child_watch_add(pid, terminar_karaoke_ia, NULL);
  }

  g_free(cmd);
  g_free(qpython);
  g_free(qscript);
  g_free(qurl);
  g_free(qdir);
  g_free(python);
  g_free(script);
  g_free(dir);
}

static void cb_karaoke_ia_youtube(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Karaoke IA (ARIA) desde YouTube", NULL, GTK_DIALOG_MODAL,
      "_Cancelar", GTK_RESPONSE_CANCEL, "_Aceptar", GTK_RESPONSE_ACCEPT, NULL);
  GtkWidget *c = gtk_dialog_get_content_area(GTK_DIALOG(d));
  GtkWidget *l = gtk_label_new("Pega la URL de YouTube:");
  gtk_container_add(GTK_CONTAINER(c), l);
  GtkWidget *ent = gtk_entry_new();
  gtk_entry_set_width_chars(GTK_ENTRY(ent), 60);
  gtk_container_add(GTK_CONTAINER(c), ent);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const gchar *t = gtk_entry_get_text(GTK_ENTRY(ent));
    if (t && *t)
      descargar_karaoke_ia(t);
  }
  gtk_widget_destroy(d);
}

static void cb_karaoke_youtube(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Karaoke desde YouTube", GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
      "Cancelar", GTK_RESPONSE_CANCEL, "Crear karaoke", GTK_RESPONSE_ACCEPT,
      NULL);
  GtkWidget *ent = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(ent),
                                 "https://www.youtube.com/watch?v=...");
  GtkWidget *nota = gtk_label_new(
      "Descarga el audio, quita la voz y usa los subtítulos como letra.");
  gtk_label_set_line_wrap(GTK_LABEL(nota), TRUE);
  GtkWidget *caja = gtk_dialog_get_content_area(GTK_DIALOG(d));
  gtk_box_pack_start(GTK_BOX(caja), nota, FALSE, FALSE, 6);
  gtk_box_pack_start(GTK_BOX(caja), ent, FALSE, FALSE, 6);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const gchar *t = gtk_entry_get_text(GTK_ENTRY(ent));
    if (t && *t)
      descargar_karaoke_ia(t);
  }
  gtk_widget_destroy(d);
}

/* Menú del botón ADD: archivos, carpeta o URL en línea */
static void cb_menu_add(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  GtkWidget *m = gtk_menu_new();
  GtkWidget *i_url = gtk_menu_item_new_with_label("URL / radio / YouTube...");
  GtkWidget *i_arch = gtk_menu_item_new_with_label("Archivo(s) del PC...");
  GtkWidget *i_carp = gtk_menu_item_new_with_label("Carpeta del PC...");
  GtkWidget *i_karayt = gtk_menu_item_new_with_label("Karaoke desde YouTube...");
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_url);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_arch);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_carp);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i_karayt);
  g_signal_connect(i_url, "activate", G_CALLBACK(cb_agregar_url_dialogo), NULL);
  g_signal_connect(i_arch, "activate", G_CALLBACK(cb_agregar_archivos), NULL);
  g_signal_connect(i_carp, "activate", G_CALLBACK(cb_agregar_carpeta), NULL);
  g_signal_connect(i_karayt, "activate", G_CALLBACK(cb_karaoke_youtube), NULL);
  gtk_widget_show_all(m);
  gtk_menu_popup_at_pointer(GTK_MENU(m), NULL);
}

static void cb_menu_rem(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *m = gtk_menu_new();
  GtkWidget *i1 = gtk_menu_item_new_with_label("Quitar seleccionada");
  GtkWidget *i2 = gtk_menu_item_new_with_label("Recortar (quitar no seleccionadas)");
  GtkWidget *i3 = gtk_menu_item_new_with_label("Quitar duplicadas");
  GtkWidget *i4 = gtk_menu_item_new_with_label("Vaciar lista");
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i1);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i2);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i3);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i4);
  g_signal_connect(i1, "activate", G_CALLBACK(cb_quitar), NULL);
  g_signal_connect(i2, "activate", G_CALLBACK(cb_recortar), NULL);
  g_signal_connect(i3, "activate", G_CALLBACK(cb_quitar_duplicados), NULL);
  g_signal_connect(i4, "activate", G_CALLBACK(cb_vaciar), NULL);
  gtk_widget_show_all(m);
  gtk_menu_popup_at_pointer(GTK_MENU(m), NULL);
}

static void cb_menu_sel(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *m = gtk_menu_new();
  GtkWidget *i1 = gtk_menu_item_new_with_label("Seleccionar todo");
  GtkWidget *i2 = gtk_menu_item_new_with_label("Seleccionar nada");
  GtkWidget *i3 = gtk_menu_item_new_with_label("Invertir selección");
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i1);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i2);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i3);
  g_signal_connect(i1, "activate", G_CALLBACK(cb_sel_todos_dummy), NULL);
  g_signal_connect(i2, "activate", G_CALLBACK(cb_sel_ninguno), NULL);
  g_signal_connect(i3, "activate", G_CALLBACK(cb_sel_invertir), NULL);
  gtk_widget_show_all(m);
  gtk_menu_popup_at_pointer(GTK_MENU(m), NULL);
}

static void cb_sel_todos_dummy(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
  gtk_tree_selection_select_all(sel);
  gtk_widget_queue_draw(area_playlist);
}

static void cb_menu_misc(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *m = gtk_menu_new();
  GtkWidget *i1 = gtk_menu_item_new_with_label("Ordenar por título");
  GtkWidget *i1a = gtk_menu_item_new_with_label("Ordenar por artista");
  GtkWidget *i1d = gtk_menu_item_new_with_label("Ordenar por duración");
  GtkWidget *i2 = gtk_menu_item_new_with_label("Invertir lista");
  GtkWidget *i3 = gtk_menu_item_new_with_label("Aleatorio");
  GtkWidget *i4 = gtk_menu_item_new_with_label("Guardar lista (.m3u)...");
  GtkWidget *i4b = gtk_menu_item_new_with_label("Guardar lista (.pls)...");
  GtkWidget *i5 = gtk_menu_item_new_with_label("Cargar lista...");
  GtkWidget *i6 = gtk_menu_item_new_with_label("Información del archivo");
  GtkWidget *i7 = gtk_menu_item_new_with_label("Saltar a tiempo...");
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i1);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i1a);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i1d);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i2);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i3);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i4);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i4b);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i5);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i6);
  gtk_menu_shell_append(GTK_MENU_SHELL(m), i7);
  g_signal_connect(i1, "activate", G_CALLBACK(cb_ordenar_titulo), NULL);
  g_signal_connect(i1a, "activate", G_CALLBACK(cb_ordenar_artista), NULL);
  g_signal_connect(i1d, "activate", G_CALLBACK(cb_ordenar_duracion), NULL);
  g_signal_connect(i2, "activate", G_CALLBACK(cb_invertir_lista), NULL);
  g_signal_connect(i3, "activate", G_CALLBACK(cb_aleatorio_lista), NULL);
  g_signal_connect(i4, "activate", G_CALLBACK(cb_guardar_lista), NULL);
  g_signal_connect(i4b, "activate", G_CALLBACK(cb_guardar_pls), NULL);
  g_signal_connect(i5, "activate", G_CALLBACK(cb_cargar_lista), NULL);
  g_signal_connect(i6, "activate", G_CALLBACK(cb_info_archivo), NULL);
  g_signal_connect(i7, "activate", G_CALLBACK(cb_saltar_tiempo), NULL);
  gtk_widget_show_all(m);
  gtk_menu_popup_at_pointer(GTK_MENU(m), NULL);
}

static gboolean lista_vacia(void)
{
  return gtk_tree_model_iter_n_children(GTK_TREE_MODEL(modelo), NULL) == 0;
}

static void cb_agregar_archivos(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Añadir audio o vídeo", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_OPEN,
      "Cancelar", GTK_RESPONSE_CANCEL, "Añadir", GTK_RESPONSE_ACCEPT, NULL);
  gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d), TRUE);

  GtkFileFilter *f = gtk_file_filter_new();
  gtk_file_filter_set_name(f, "Audio");
  gtk_file_filter_add_pattern(f, "*.mp3");
  gtk_file_filter_add_pattern(f, "*.MP3");
  gtk_file_filter_add_pattern(f, "*.flac");
  gtk_file_filter_add_pattern(f, "*.wav");
  gtk_file_filter_add_pattern(f, "*.ogg");
  gtk_file_filter_add_pattern(f, "*.opus");
  gtk_file_filter_add_pattern(f, "*.m4a");
  gtk_file_filter_add_pattern(f, "*.aac");
  gtk_file_filter_add_pattern(f, "*.wma");
  gtk_file_filter_add_pattern(f, "*.aiff");
  gtk_file_filter_set_name(f, "Audio y vídeo");
  gtk_file_filter_add_pattern(f, "*.mp4");
  gtk_file_filter_add_pattern(f, "*.mkv");
  gtk_file_filter_add_pattern(f, "*.avi");
  gtk_file_filter_add_pattern(f, "*.webm");
  gtk_file_filter_add_pattern(f, "*.mov");
  gtk_file_filter_add_pattern(f, "*.flv");
  gtk_file_filter_add_pattern(f, "*.wmv");
  gtk_file_filter_add_pattern(f, "*.mpg");
  gtk_file_filter_add_pattern(f, "*.mpeg");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), f);

  gboolean era_vacia = lista_vacia();

  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    GSList *lista = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
    for (GSList *l = lista; l; l = l->next)
      agregar_ruta((const char *)l->data);
    g_slist_free_full(lista, g_free);

    if (era_vacia && !lista_vacia()) {
      GtkTreeIter primera;
      if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
        reproducir_fila(&primera);
    }
  }
  gtk_widget_destroy(d);
}

static void cb_agregar_carpeta(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Añadir una carpeta", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
      "Cancelar", GTK_RESPONSE_CANCEL, "Añadir", GTK_RESPONSE_ACCEPT, NULL);

  gboolean era_vacia = lista_vacia();

  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *carpeta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    GDir *dir = g_dir_open(carpeta, 0, NULL);
    if (dir) {
      GPtrArray *rutas = g_ptr_array_new_with_free_func(g_free);
      const gchar *nombre;
      while ((nombre = g_dir_read_name(dir)) != NULL) {
        gchar *ruta = g_build_filename(carpeta, nombre, NULL);
        if (g_file_test(ruta, G_FILE_TEST_IS_REGULAR) && es_audio(ruta))
          g_ptr_array_add(rutas, ruta);
        else
          g_free(ruta);
      }
      g_dir_close(dir);
      g_ptr_array_sort(rutas, (GCompareFunc)g_strcmp0);
      for (guint i = 0; i < rutas->len; i++)
        agregar_ruta((const char *)g_ptr_array_index(rutas, i));
      g_ptr_array_free(rutas, TRUE);
    }
    g_free(carpeta);

    if (era_vacia && !lista_vacia()) {
      GtkTreeIter primera;
      if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
        reproducir_fila(&primera);
    }
  }
  gtk_widget_destroy(d);
}

static void cb_quitar(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
  GtkTreeIter it;
  GtkTreeModel *m = GTK_TREE_MODEL(filtro);

  if (gtk_tree_selection_get_selected(sel, NULL, &it)) {
    gchar *uri = NULL;
    gtk_tree_model_get(m, &it, COL_URI, &uri, -1);
    GtkTreeIter hijo;
    gtk_tree_model_filter_convert_iter_to_child_iter(filtro, &hijo, &it);
    gtk_list_store_remove(modelo, &hijo);
    if (uri && uri_actual && strcmp(uri, uri_actual) == 0)
      detener();
    g_free(uri);
  }
}

static void cb_arrastre_recibido(GtkWidget *w, GdkDragContext *ctx, gint x, gint y,
                                 GtkSelectionData *data, guint info, guint time, gpointer datos)
{
  (void)w; (void)x; (void)y; (void)info; (void)datos;
  gchar **uris = gtk_selection_data_get_uris(data);
  if (!uris) {
    gtk_drag_finish(ctx, FALSE, FALSE, time);
    return;
  }
  gboolean era_vacia = lista_vacia();
  for (gint i = 0; uris[i]; i++) {
    gchar *ruta = g_filename_from_uri(uris[i], NULL, NULL);
    if (!ruta) continue;
    if (g_file_test(ruta, G_FILE_TEST_IS_DIR)) {
      GDir *dir = g_dir_open(ruta, 0, NULL);
      if (dir) {
        GPtrArray *rutas = g_ptr_array_new_with_free_func(g_free);
        const gchar *nombre;
        while ((nombre = g_dir_read_name(dir)) != NULL) {
          gchar *r = g_build_filename(ruta, nombre, NULL);
          if (g_file_test(r, G_FILE_TEST_IS_REGULAR) && es_audio(r))
            g_ptr_array_add(rutas, r);
          else
            g_free(r);
        }
        g_dir_close(dir);
        g_ptr_array_sort(rutas, (GCompareFunc)g_strcmp0);
        for (guint j = 0; j < rutas->len; j++)
          agregar_ruta((const char *)g_ptr_array_index(rutas, j));
        g_ptr_array_free(rutas, TRUE);
      }
    } else if (es_audio(ruta)) {
      agregar_ruta(ruta);
    }
    g_free(ruta);
  }
  g_strfreev(uris);
  if (era_vacia && !lista_vacia()) {
    GtkTreeIter primera;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
      reproducir_fila(&primera);
  }
  gtk_widget_queue_draw(area_playlist);
  gtk_drag_finish(ctx, TRUE, FALSE, time);
}

static void cb_vaciar(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  detener();
  gtk_list_store_clear(modelo);
  g_free(uri_actual);
  uri_actual = NULL;
  g_free(titulo_actual);
  titulo_actual = NULL;
  refrescar_etiqueta_pista();
}

static void cb_recortar(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
  GtkTreeIter it;
  gboolean primero = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &it);
  /* recolectar filas no seleccionadas */
  GList *a_borrar = NULL;
  while (primero) {
    if (!gtk_tree_selection_iter_is_selected(sel, &it)) {
      GtkTreeIter hijo;
      gtk_tree_model_filter_convert_iter_to_child_iter(filtro, &hijo, &it);
      a_borrar = g_list_append(a_borrar, gtk_tree_row_reference_new(GTK_TREE_MODEL(modelo), gtk_tree_model_get_path(GTK_TREE_MODEL(modelo), &hijo)));
    }
    primero = gtk_tree_model_iter_next(GTK_TREE_MODEL(filtro), &it);
  }
  for (GList *l = a_borrar; l; l = l->next) {
    GtkTreePath *p = gtk_tree_row_reference_get_path((GtkTreeRowReference *)l->data);
    if (p) {
      GtkTreeIter ii;
      if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo), &ii, p))
        gtk_list_store_remove(modelo, &ii);
      gtk_tree_path_free(p);
    }
    gtk_tree_row_reference_free((GtkTreeRowReference *)l->data);
  }
  g_list_free(a_borrar);
  /* si se borró la actual, detener */
  if (uri_actual && !iter_de_uri(GTK_TREE_MODEL(filtro), uri_actual, &it))
    detener();
  gtk_widget_queue_draw(area_playlist);
}

static void cb_quitar_duplicados(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  /* recolectar URIs vistos */
  GHashTable *vistos = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  GList *a_borrar = NULL;
  GtkTreeIter it;
  gboolean ok = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &it);
  while (ok) {
    gchar *uri = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(filtro), &it, COL_URI, &uri, -1);
    if (uri && g_hash_table_contains(vistos, uri)) {
      GtkTreeIter hijo;
      gtk_tree_model_filter_convert_iter_to_child_iter(filtro, &hijo, &it);
      a_borrar = g_list_append(a_borrar, gtk_tree_row_reference_new(GTK_TREE_MODEL(modelo), gtk_tree_model_get_path(GTK_TREE_MODEL(modelo), &hijo)));
    } else if (uri) {
      g_hash_table_add(vistos, g_strdup(uri));
    }
    g_free(uri);
    ok = gtk_tree_model_iter_next(GTK_TREE_MODEL(filtro), &it);
  }
  for (GList *l = a_borrar; l; l = l->next) {
    GtkTreePath *p = gtk_tree_row_reference_get_path((GtkTreeRowReference *)l->data);
    if (p) {
      GtkTreeIter ii;
      if (gtk_tree_model_get_iter(GTK_TREE_MODEL(modelo), &ii, p))
        gtk_list_store_remove(modelo, &ii);
      gtk_tree_path_free(p);
    }
    gtk_tree_row_reference_free((GtkTreeRowReference *)l->data);
  }
  g_list_free(a_borrar);
  g_hash_table_destroy(vistos);
  gtk_widget_queue_draw(area_playlist);
}

static void cb_sel_ninguno(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
  gtk_tree_selection_unselect_all(sel);
  gtk_widget_queue_draw(area_playlist);
}

static void cb_sel_invertir(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
  GtkTreeIter it;
  gboolean ok = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &it);
  while (ok) {
    if (gtk_tree_selection_iter_is_selected(sel, &it))
      gtk_tree_selection_unselect_iter(sel, &it);
    else
      gtk_tree_selection_select_iter(sel, &it);
    ok = gtk_tree_model_iter_next(GTK_TREE_MODEL(filtro), &it);
  }
  gtk_widget_queue_draw(area_playlist);
}

static void cb_ordenar_titulo(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(modelo), COL_TITULO, GTK_SORT_ASCENDING);
  gtk_widget_queue_draw(area_playlist);
}

static void cb_invertir_lista(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  /* recolectar filas */
  GList *filas = NULL;
  GtkTreeIter it;
  gboolean ok = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo), &it);
  while (ok) {
    gchar *titulo = NULL, *uri = NULL, *dur = NULL, *art = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(modelo), &it, COL_TITULO, &titulo, COL_URI, &uri,
                       COL_DURACION, &dur, COL_ARTISTA, &art, -1);
    filas = g_list_prepend(filas, g_strdup_printf("%s\t%s\t%s\t%s", titulo ? titulo : "", uri ? uri : "",
                                                  dur ? dur : "", art ? art : ""));
    ok = gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo), &it);
  }
  gtk_list_store_clear(modelo);
  for (GList *l = filas; l; l = l->next) {
    gchar **partes = g_strsplit((char *)l->data, "\t", 4);
    GtkTreeIter ni;
    gtk_list_store_append(modelo, &ni);
    gtk_list_store_set(modelo, &ni, COL_TITULO, partes[0], COL_URI, partes[1] ? partes[1] : "",
                       COL_DURACION, partes[2] ? partes[2] : "", COL_ARTISTA, partes[3] ? partes[3] : "", -1);
    g_strfreev(partes);
    g_free(l->data);
  }
  g_list_free(filas);
  gtk_widget_queue_draw(area_playlist);
}

static void cb_aleatorio_lista(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  /* recolectar, barajar, reinsertar */
  GList *filas = NULL;
  GtkTreeIter it;
  gboolean ok = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo), &it);
  while (ok) {
    gchar *titulo = NULL, *uri = NULL, *dur = NULL, *art = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(modelo), &it, COL_TITULO, &titulo, COL_URI, &uri,
                       COL_DURACION, &dur, COL_ARTISTA, &art, -1);
    filas = g_list_append(filas, g_strdup_printf("%s\t%s\t%s\t%s", titulo ? titulo : "", uri ? uri : "",
                                                dur ? dur : "", art ? art : ""));
    ok = gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo), &it);
  }
  /* Fisher-Yates sobre array */
  guint n = g_list_length(filas);
  gchar **arr = g_new(gchar *, n);
  guint i = 0;
  for (GList *l = filas; l; l = l->next) arr[i++] = (gchar *)l->data;
  for (i = n; i > 1; i--) {
    guint j = g_random_int_range(0, i);
    gchar *tmp = arr[i-1]; arr[i-1] = arr[j]; arr[j] = tmp;
  }
  gtk_list_store_clear(modelo);
  for (i = 0; i < n; i++) {
    gchar **partes = g_strsplit(arr[i], "\t", 4);
    GtkTreeIter ni;
    gtk_list_store_append(modelo, &ni);
    gtk_list_store_set(modelo, &ni, COL_TITULO, partes[0], COL_URI, partes[1] ? partes[1] : "",
                       COL_DURACION, partes[2] ? partes[2] : "", COL_ARTISTA, partes[3] ? partes[3] : "", -1);
    g_strfreev(partes);
    g_free(arr[i]);
  }
  g_free(arr);
  g_list_free(filas);
  gtk_widget_queue_draw(area_playlist);
}

static void cb_guardar_lista(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Guardar lista de reproducción", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_SAVE,
      "Cancelar", GTK_RESPONSE_CANCEL, "Guardar", GTK_RESPONSE_ACCEPT, NULL);
  gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *ruta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    FILE *f = fopen(ruta, "w");
    if (f) {
      fprintf(f, "#EXTM3U\n");
      GtkTreeIter it;
      gboolean ok = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo), &it);
      while (ok) {
        gchar *uri = NULL, *titulo = NULL;
        gtk_tree_model_get(GTK_TREE_MODEL(modelo), &it, COL_URI, &uri, COL_TITULO, &titulo, -1);
        if (uri) {
          fprintf(f, "#EXTINF:-1,%s\n", titulo ? titulo : "");
          fprintf(f, "%s\n", uri);
        }
        g_free(uri); g_free(titulo);
        ok = gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo), &it);
      }
      fclose(f);
    }
    g_free(ruta);
  }
  gtk_widget_destroy(d);
}

static void cb_guardar_pls(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Guardar lista PLS", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_SAVE,
      "Cancelar", GTK_RESPONSE_CANCEL, "Guardar", GTK_RESPONSE_ACCEPT, NULL);
  gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *ruta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    FILE *f = fopen(ruta, "w");
    if (f) {
      fprintf(f, "[playlist]\n");
      GtkTreeIter it;
      gboolean ok = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(modelo), &it);
      gint n = 0;
      while (ok) {
        gchar *uri = NULL;
        gtk_tree_model_get(GTK_TREE_MODEL(modelo), &it, COL_URI, &uri, -1);
        if (uri) {
          n++;
          fprintf(f, "File%d=%s\n", n, uri);
          fprintf(f, "Title%d=\n", n);
        }
        g_free(uri);
        ok = gtk_tree_model_iter_next(GTK_TREE_MODEL(modelo), &it);
      }
      fprintf(f, "NumberOfEntries=%d\n", n);
      fprintf(f, "Version=2\n");
      fclose(f);
    }
    g_free(ruta);
  }
  gtk_widget_destroy(d);
}

static void cb_cargar_lista(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Cargar lista de reproducción", GTK_WINDOW(ventana), GTK_FILE_CHOOSER_ACTION_OPEN,
      "Cancelar", GTK_RESPONSE_CANCEL, "Abrir", GTK_RESPONSE_ACCEPT, NULL);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    gchar *ruta = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
    FILE *f = fopen(ruta, "r");
    if (f) {
      gboolean era_vacia = lista_vacia();
      char linea[4096];
      while (fgets(linea, sizeof(linea), f)) {
        linea[strcspn(linea, "\r\n")] = 0;
        if (linea[0] == '#' || linea[0] == '[' || linea[0] == 0) continue;
        if (strchr(linea, '=')) {
          /* formato PLS: FileN=ruta */
          gchar **p = g_strsplit(linea, "=", 2);
          if (p && p[0] && g_ascii_strncasecmp(p[0], "File", 4) == 0 && p[1])
            agregar_ruta(p[1]);
          g_strfreev(p);
        } else {
          agregar_ruta(linea);
        }
      }
      fclose(f);
      if (era_vacia && !lista_vacia()) {
        GtkTreeIter primera;
        if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
          reproducir_fila(&primera);
      }
    }
    g_free(ruta);
  }
  gtk_widget_destroy(d);
}

static void cb_info_archivo(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
  GtkTreeIter it;
  if (!gtk_tree_selection_get_selected(sel, NULL, &it)) {
    /* usar la pista actual */
    if (!uri_actual) return;
  } else {
    gchar *u = NULL;
    gtk_tree_model_get(GTK_TREE_MODEL(filtro), &it, COL_URI, &u, -1);
    if (u) { g_free(uri_actual); uri_actual = g_strdup(u); g_free(u); }
  }
  if (!uri_actual) return;
  gchar *base = g_path_get_basename(uri_actual);
  gchar *msg = g_strdup_printf("Archivo: %s\nRuta: %s\nDuración: %s",
      base ? base : "?", uri_actual,
      formatear_tiempo(duracion_ns));
  GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
      GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "%s", msg);
  gtk_dialog_run(GTK_DIALOG(dlg));
  gtk_widget_destroy(dlg);
  g_free(base); g_free(msg);
}

static void cb_saltar_tiempo(GtkWidget *w, gpointer datos)
{
  (void)w; (void)datos;
  GtkWidget *d = gtk_dialog_new_with_buttons(
      "Saltar a tiempo", GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
      "Cancelar", GTK_RESPONSE_CANCEL, "Ir", GTK_RESPONSE_ACCEPT, NULL);
  GtkWidget *e = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(e), "segundos o mm:ss");
  gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))), e, FALSE, FALSE, 6);
  gtk_widget_show_all(d);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    const gchar *t = gtk_entry_get_text(GTK_ENTRY(e));
    gint seg = 0, min = 0;
    if (strchr(t, ':')) {
      sscanf(t, "%d:%d", &min, &seg);
      seg += min * 60;
    } else {
      seg = atoi(t);
    }
    if (fn_seek_simple && playbin) {
      fn_seek_simple(playbin, GST_FORMAT_TIME,
                     GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE,
                     (gint64)seg * 1000000000LL);
      posicion_ns = (guint64)seg * 1000000000ULL;
    }
  }
  gtk_widget_destroy(d);
}

static void cb_fila_activada(GtkTreeView *v, GtkTreePath *camino,
                             GtkTreeViewColumn *col, gpointer datos)
{
  (void)v;
  (void)col;
  (void)datos;
  GtkTreeIter it;
  if (gtk_tree_model_get_iter(GTK_TREE_MODEL(filtro), &it, camino))
    reproducir_fila(&it);
}

static void cb_buscar(GtkEditable *e, gpointer datos)
{
  (void)e;
  (void)datos;
  gtk_tree_model_filter_refilter(filtro);
}

static void cb_encolar(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
  GtkTreeIter it;
  if (!gtk_tree_selection_get_selected(sel, NULL, &it))
    return;
  gchar *uri = NULL;
  gtk_tree_model_get(GTK_TREE_MODEL(filtro), &it, COL_URI, &uri, -1);
  if (!uri)
    return;
  if (!cola_siguiente)
    cola_siguiente = g_queue_new();
  g_queue_push_tail(cola_siguiente, uri);
}

static void cb_ordenar_artista(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(modelo), COL_ARTISTA,
                                       GTK_SORT_ASCENDING);
  gtk_widget_queue_draw(area_playlist);
}

static void cb_ordenar_duracion(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(modelo), COL_DURACION,
                                       GTK_SORT_ASCENDING);
  gtk_widget_queue_draw(area_playlist);
}

static void cb_play_pausa(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  if (!playbin || !fn_set_state) {
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(ventana), GTK_DIALOG_MODAL,
        GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
        "No hay GStreamer en el sistema. Instala gstreamer1.0-plugins-base y gstreamer1.0-plugins-good.");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    return;
  }

  if (reproduciendo) {
    fn_set_state(playbin, GST_STATE_PAUSED);
    reproduciendo = FALSE;
    gtk_button_set_label(GTK_BUTTON(boton_play), "▶  Seguir");
    skin_refrescar();
    return;
  }

  if (uri_actual) {
    if (duracion_ns > 0 && posicion_ns >= duracion_ns) {
      reproducir_uri(uri_actual, titulo_actual);
      return;
    }
    fn_set_state(playbin, GST_STATE_PLAYING);
    reproduciendo = TRUE;
    gtk_button_set_label(GTK_BUTTON(boton_play), "❚❚  Pausa");
    skin_refrescar();
    return;
  }

  GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(vista));
  GtkTreeIter it;
  if (gtk_tree_selection_get_selected(sel, NULL, &it)) {
    reproducir_fila(&it);
  } else if (!lista_vacia()) {
    GtkTreeIter primera;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
      reproducir_fila(&primera);
  }
}

static void cb_parar(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  detener();
  skin_refrescar();
}

static void cb_anterior(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  avanzar(-1, TRUE);
}

static void cb_siguiente(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  avanzar(1, TRUE);
}

static void cb_volumen(GtkRange *r, gpointer datos)
{
  (void)datos;
  silenciado = FALSE;
  aplicar_volumen(gtk_range_get_value(r) / 100.0);
  skin_refrescar();
}

/* Abre la ventana de Milkdrop (projectM) que va aparte. */
static void cb_milkdrop(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;

  gchar *exe = g_file_read_link("/proc/self/exe", NULL);
  if (!exe)
    return;
  gchar *dir = g_path_get_dirname(exe);
  gchar *visor = g_build_filename(dir, "visualizador_milkdrop", NULL);

  if (!g_file_test(visor, G_FILE_TEST_IS_EXECUTABLE)) {
    GtkWidget *d = gtk_message_dialog_new(
        GTK_WINDOW(ventana), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "Falta el visualizador.\n\nCompila con:  make");
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
  } else {
    gchar *presets = g_build_filename(dir, "..", "extraido", "Plugins",
                                       "Milkdrop2", "presets", NULL);
    gchar *argv[] = { visor, "--presets", presets, NULL };
    GError *e = NULL;
    if (!g_spawn_async(dir, argv, NULL,
                       G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD, NULL,
                       NULL, NULL, &e)) {
      g_printerr("No pude abrir Milkdrop: %s\n", e ? e->message : "error");
      if (e)
        g_error_free(e);
    }
    g_free(presets);
  }
  g_free(visor);
  g_free(dir);
  g_free(exe);
}

static void cb_repetir(GtkToggleButton *b, gpointer datos)
{
  (void)datos;
  repetir = gtk_toggle_button_get_active(b);
}

static void cb_aleatorio(GtkToggleButton *b, gpointer datos)
{
  (void)datos;
  aleatorio = gtk_toggle_button_get_active(b);
}

static gboolean cb_cambiar_posicion(GtkRange *r, GtkScrollType t, gdouble v,
                                    gpointer datos)
{
  (void)r;
  (void)t;
  (void)datos;

  if (cambiando_escala || !playbin || duracion_ns <= 0)
    return FALSE;

  gint64 destino = (gint64)((v / 1000.0) * (gdouble)duracion_ns);
  fn_seek_simple(playbin, GST_FORMAT_TIME,
                 GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, destino);
  posicion_ns = destino;
  return FALSE;
}

static gboolean cb_tecla(GtkWidget *w, GdkEventKey *ev, gpointer datos)
{
  (void)w;
  (void)datos;

  if (ev->state & GDK_CONTROL_MASK) {
    if (ev->keyval == GDK_KEY_s) {
      guardar_lista(NULL, NULL);
      return TRUE;
    }
    if (ev->keyval == GDK_KEY_o) {
      cb_agregar_archivos(NULL, NULL);
      return TRUE;
    }
    if (ev->keyval == GDK_KEY_d) {
      alternar_doble();
      return TRUE;
    }
    return FALSE;
  }

  switch (ev->keyval) {
    case GDK_KEY_space:
      cb_play_pausa(NULL, NULL);
      return TRUE;
    case GDK_KEY_m:
      alternar_silencio();
      return TRUE;
    case GDK_KEY_l:
      cb_mostrar_eq(NULL, NULL);
      return TRUE;
    case GDK_KEY_Left:
      buscar_relativo(-5 * GST_SECOND);
      return TRUE;
    case GDK_KEY_Right:
      buscar_relativo(5 * GST_SECOND);
      return TRUE;
    case GDK_KEY_n:
      cb_siguiente(NULL, NULL);
      return TRUE;
    case GDK_KEY_b:
      cb_anterior(NULL, NULL);
      return TRUE;
    case GDK_KEY_s:
      cb_parar(NULL, NULL);
      return TRUE;
    case GDK_KEY_v:
      cb_milkdrop(NULL, NULL);
      return TRUE;
    case GDK_KEY_q:
      cb_media_library(NULL, NULL);
      return TRUE;
    case GDK_KEY_a:
      cb_visualizaciones(NULL, NULL);
      return TRUE;
    case GDK_KEY_r:
      cb_transmision(NULL, NULL);
      return TRUE;
    case GDK_KEY_k:
      mostrar_karaoke(NULL, NULL);
      return TRUE;
    case GDK_KEY_c:
      mostrar_caratula(NULL, NULL);
      return TRUE;
    default:
      return FALSE;
  }
}

/* Lee los mensajes del elemento spectrum y guarda los niveles en dB */
static void leer_espectro(void)
{
  if (!bus_gst || !fn_bus_timed_pop_filtered || !fn_message_get_structure ||
      !fn_structure_get_name || !fn_structure_get_value ||
      !fn_structure_get_field_type || !fn_value_list_get_size ||
      !fn_value_list_get_value)
    return;

  void *msg;
  /* GST_MESSAGE_ELEMENT = 32 */
  while ((msg = fn_bus_timed_pop_filtered(bus_gst, 0, 32)) != NULL) {
    void *st = fn_message_get_structure(msg);
    if (st && strcmp(fn_structure_get_name(st), "spectrum") == 0) {
      const void *val = fn_structure_get_value(st, "magnitude");
      GType t = fn_structure_get_field_type(st, "magnitude");
      if (val && g_type_name(t) &&
          strcmp(g_type_name(t), "GstValueList") == 0) {
        guint n = fn_value_list_get_size(val);
        if (n > 64)
          n = 64;
        for (guint i = 0; i < n; i++) {
          const GValue *v = fn_value_list_get_value(val, i);
          if (v)
            niveles_espectro[i] = g_value_get_float(v);
        }
        n_niveles_espectro = (gint)n;
      }
    }
    fn_message_unref(msg);
  }
}

/* Mira si GStreamer dio un error (por ejemplo, una URL que no existe) */
static void revisar_bus(void)
{
  if (!bus_gst || !fn_bus_timed_pop_filtered)
    return;

  leer_espectro();

  /* Etiquetas (radio): leer el nombre de la emisora/canción */
  if (fn_message_parse_tag && fn_tag_list_get_string) {
    void *tmsg = fn_bus_timed_pop_filtered(bus_gst, 0, 16 /* GST_MESSAGE_TAG */);
    if (tmsg) {
      void *tags = NULL;
      fn_message_parse_tag(tmsg, &tags);
      if (tags) {
        gchar *titulo = NULL;
        if (fn_tag_list_get_string(tags, "title", &titulo) && titulo && *titulo) {
          g_free(titulo_actual);
          titulo_actual = g_strdup(titulo);
          refrescar_etiqueta_pista();
        } else if (fn_tag_list_get_string(tags, "organization", &titulo) && titulo && *titulo) {
          g_free(titulo_actual);
          titulo_actual = g_strdup(titulo);
          refrescar_etiqueta_pista();
        }
        if (titulo) g_free(titulo);
      }
      fn_message_unref(tmsg);
    }
  }

  void *msg = fn_bus_timed_pop_filtered(bus_gst, 0, 2 /* GST_MESSAGE_ERROR */);
  if (!msg)
    return;

  GError *err = NULL;
  gchar *depurar = NULL;
  fn_message_parse_error(msg, &err, &depurar);
  fn_message_unref(msg);
  if (!err)
    return;

  reproduciendo = FALSE;
  if (boton_play)
    gtk_button_set_label(GTK_BUTTON(boton_play), "▶  Reproducir");
  skin_refrescar();

  if (modo_autotest) {
    g_printerr("autotest: error de audio: %s\n", err->message);
  } else if (g_strcmp0(ultimo_error_uri, uri_actual) != 0) {
    g_free(ultimo_error_uri);
    ultimo_error_uri = g_strdup(uri_actual);
    gchar *texto = g_strdup_printf("No pude reproducir esta dirección:\n\n%s",
                                   err->message);
    aviso(texto);
    g_free(texto);
  }
  g_error_free(err);
  g_free(depurar);
}

static gboolean cb_reloj(gpointer datos)
{
  (void)datos;

  revisar_bus();

  if (modo_autotest) {
    autotest_ms += 250;
    g_print("autotest %d ms pos=%" G_GINT64_FORMAT "\n", autotest_ms, posicion_ns);
    if (posicion_ns > 1200 * GST_SECOND / 1000) {
      g_print("autotest OK: el audio avanza\n");
      g_print("skin: %s\n", skin.activa ? "cargada" : "sin cargar");
      codigo_salida = 0;
      gtk_main_quit();
      return G_SOURCE_REMOVE;
    }
    if (autotest_ms >= 12000) {
      g_print("autotest FALLO: el audio no avanza\n");
      codigo_salida = 1;
      gtk_main_quit();
      return G_SOURCE_REMOVE;
    }
  }

  if (!playbin || !uri_actual || !reproduciendo) {
    /* Al pausar, el analizador baja poco a poco */
    for (gint i = 0; i < n_niveles_espectro; i++)
      niveles_espectro[i] *= 0.8;
    if (n_niveles_espectro > 0 && skin.activa)
      skin_refrescar();
    if (factor_fundido != 1.0) {
      factor_fundido = 1.0;
      if (atenuador)
        g_object_set(atenuador, "amplification",
                     audio_mejorado ? 0.7 : 1.0, NULL);
    }
    return G_SOURCE_CONTINUE;
  }

  gint64 pos = 0, dur = 0;

  if (fn_query_position(playbin, GST_FORMAT_TIME, &pos) && pos >= 0) {
    if (pos < posicion_ns - GST_SECOND) {
      /* Canción nueva: la duración cambia. */
      duracion_ns = 0;
    }
    posicion_ns = pos;
  }
  if (fn_query_duration(playbin, GST_FORMAT_TIME, &dur) && dur > 0)
    duracion_ns = dur;

  /* Salto pendiente (marcador o cambio de cadena): ya se conoce la duración */
  if (seek_pendiente_ns >= 0 && duracion_ns > 0) {
    gint64 destino = seek_pendiente_ns;
    if (destino > duracion_ns)
      destino = duracion_ns;
    fn_seek_simple(playbin, GST_FORMAT_TIME,
                   GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE, destino);
    posicion_ns = destino;
    seek_pendiente_ns = -1;
  }

  /* Fundido: baja al final de la pista y sube al principio de la siguiente */
  if (fundido_activo && duracion_ns > 0 && atenuador) {
    gdouble f = 1.0;
    gint64 resto = duracion_ns - posicion_ns;
    if (resto < 2 * GST_SECOND && resto > 0)
      f = (gdouble)resto / (2.0 * (gdouble)GST_SECOND);
    else if (posicion_ns < 1500 * GST_SECOND / 1000)
      f = (gdouble)posicion_ns / (1.5 * (gdouble)GST_SECOND);
    if (f < 0.0) f = 0.0;
    if (f > 1.0) f = 1.0;
    if (fabs(f - factor_fundido) > 0.02) {
      factor_fundido = f;
      g_object_set(atenuador, "amplification",
                   (audio_mejorado ? 0.7 : 1.0) * factor_fundido, NULL);
    }
  }

  if (duracion_ns > 0) {
    gint64 valor = (posicion_ns * 1000) / duracion_ns;
    if (valor < 0) valor = 0;
    if (valor > 1000) valor = 1000;
    cambiando_escala = TRUE;
    gtk_range_set_value(GTK_RANGE(escala_pos), (gdouble)valor);
    cambiando_escala = FALSE;
  }

  gchar *a = formatear_tiempo(posicion_ns);
  gchar *b = formatear_tiempo(duracion_ns);
  gchar *texto = g_strdup_printf("%s / %s", a, b);
  gtk_label_set_text(GTK_LABEL(etiqueta_tiempo), texto);
  g_free(a);
  g_free(b);
  g_free(texto);

  skin_refrescar();
  if (moderna)
    gtk_widget_queue_draw(area_moderna);
  if (area_playlist && skin.activa)
    gtk_widget_queue_draw(area_playlist);
  actualizar_karaoke();
  return G_SOURCE_CONTINUE;
}

static void cargar_css(void)
{
  const char *css =
      "window { background-color: #14181d; }"
      "label { color: #b9c4d0; }"
      "label#pista { color: #7fe0c1; font-size: 14px; font-weight: bold; }"
      "label#tiempo { color: #8d9bab; font-family: monospace; }"
      "button { background-image: none; background-color: #232a33;"
      "  border: 1px solid #38414d; border-radius: 6px; color: #d7e0ea;"
      "  padding: 6px 12px; }"
      "button:hover { background-color: #2d3742; }"
      "entry { background-color: #1a2027; color: #d7e0ea;"
      "  border: 1px solid #38414d; border-radius: 6px; padding: 4px 6px; }"
      "treeview { background-color: #10141a; color: #c9d4e0; }"
      "treeview:selected { background-color: #1f6f5c; color: #ffffff; }"
      "scale trough { background-color: #232a33; border-radius: 4px; }"
      "scale highlight { background-color: #4fd1a5; border-radius: 4px; }"
      "scale slider { background-color: #d7e0ea; }"
      "menu, .menu, .context-menu { background-color: #14181d; color: #d7e0ea;"
      "  border: 1px solid #38414d; padding: 4px; }"
      "menu menuitem { background-image: none; color: #d7e0ea; padding: 4px 8px; }"
      "menu menuitem label { color: #d7e0ea; }"
      "menu menuitem:hover { background-color: #1f6f5c; color: #ffffff; }"
      "menu menuitem:hover label { color: #ffffff; }"
      "menu separator { background-color: #38414d; min-height: 1px; margin: 3px 0; }";

  GtkCssProvider *prov = gtk_css_provider_new();
  gtk_css_provider_load_from_data(prov, css, -1, NULL);
  gtk_style_context_add_provider_for_screen(
      gdk_screen_get_default(), GTK_STYLE_PROVIDER(prov),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(prov);
}

static void cb_guardar_estado(GtkWidget *w, gpointer datos)
{
  (void)w;
  (void)datos;
  gint x, y, an, al;
  gtk_window_get_position(GTK_WINDOW(ventana), &x, &y);
  gtk_window_get_size(GTK_WINDOW(ventana), &an, &al);
  /* Con skin el tamaño no se guarda: siempre abre a tamaño base 1x */
  if (skin.activa || moderna) {
    an = 0;
    al = 0;
  }
  gchar *dir = g_build_filename(g_get_home_dir(), ".config", "aria_player", NULL);
  g_mkdir_with_parents(dir, 0755);
  gchar *ruta = g_build_filename(dir, "estado.txt", NULL);
  FILE *f = fopen(ruta, "w");
  if (f) { fprintf(f, "%d %d %d %d\n", x, y, an, al); fclose(f); }
  g_free(ruta); g_free(dir);
}

static void cargar_estado(void)
{
  gchar *dir = g_build_filename(g_get_home_dir(), ".config", "aria_player", NULL);
  gchar *ruta = g_build_filename(dir, "estado.txt", NULL);
  FILE *f = fopen(ruta, "r");
  if (f) {
    gint x, y, an, al;
    if (fscanf(f, "%d %d %d %d", &x, &y, &an, &al) == 4) {
      gtk_window_move(GTK_WINDOW(ventana), x, y);
      if (!skin.activa && !moderna && an > 0 && al > 0)
        gtk_window_resize(GTK_WINDOW(ventana), an, al);
    }
    fclose(f);
  }
  g_free(ruta); g_free(dir);
}

static GtkWidget *envolver_modulo(GtkWidget *area);

static GtkWidget *envolver_modulo(GtkWidget *area)
{
  GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_pack_start(GTK_BOX(wrap), area, FALSE, FALSE, 0);
  return wrap;
}

static void construir_ventana(void)
{
  ventana = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(ventana), "ARIA PLAYER");
  gtk_window_set_decorated(GTK_WINDOW(ventana), TRUE);
  gtk_window_set_default_size(GTK_WINDOW(ventana), 420, 620);
  gtk_container_set_border_width(GTK_CONTAINER(ventana), 10);
  g_signal_connect(ventana, "destroy", G_CALLBACK(cb_guardar_estado), NULL);
  g_signal_connect(ventana, "destroy", G_CALLBACK(gtk_main_quit), NULL);
  g_signal_connect(ventana, "key-press-event", G_CALLBACK(cb_tecla), NULL);

  GtkWidget *caja = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  caja_principal = caja;
  gtk_container_add(GTK_CONTAINER(ventana), caja);

  /* Contenedor de módulos (principal, ecualizador, lista): se pueden reordenar */
  caja_modulos = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
  gtk_box_pack_start(GTK_BOX(caja), caja_modulos, FALSE, FALSE, 0);

  /* Ventana de la skin (oculta hasta cargar una) */
  area_skin = gtk_drawing_area_new();
  gtk_widget_set_size_request(area_skin, SKIN_ANCHO, SKIN_ALTO);
  gtk_widget_set_halign(area_skin, GTK_ALIGN_START);
  gtk_widget_add_events(area_skin, GDK_BUTTON_PRESS_MASK |
                                    GDK_BUTTON_RELEASE_MASK |
                                    GDK_POINTER_MOTION_MASK);
  g_signal_connect(area_skin, "draw", G_CALLBACK(cb_dibujar_skin), NULL);
  g_signal_connect(area_skin, "button-press-event", G_CALLBACK(cb_skin_press), NULL);
  g_signal_connect(area_skin, "button-release-event", G_CALLBACK(cb_skin_release), NULL);
  g_signal_connect(area_skin, "motion-notify-event", G_CALLBACK(cb_skin_motion), NULL);

  /* Ventana de la skin moderna (oculta hasta cargar una .wal) */
  area_moderna = gtk_drawing_area_new();
  gtk_widget_set_halign(area_moderna, GTK_ALIGN_START);
  gtk_widget_add_events(area_moderna, GDK_BUTTON_PRESS_MASK |
                                    GDK_BUTTON_RELEASE_MASK |
                                    GDK_POINTER_MOTION_MASK);
  g_signal_connect(area_moderna, "draw", G_CALLBACK(cb_dibujar_moderna), NULL);
  g_signal_connect(area_moderna, "button-press-event", G_CALLBACK(cb_moderna_press), NULL);
  g_signal_connect(area_moderna, "button-release-event", G_CALLBACK(cb_moderna_release), NULL);
  g_signal_connect(area_moderna, "motion-notify-event", G_CALLBACK(cb_moderna_motion), NULL);
  gtk_box_pack_start(GTK_BOX(caja), area_moderna, FALSE, FALSE, 0);

  /* Lista dibujada con la skin clásica */
  area_playlist = gtk_drawing_area_new();
  gtk_widget_set_size_request(area_playlist, PL_ANCHO, PL_ALTO);
  gtk_widget_set_halign(area_playlist, GTK_ALIGN_START);
  gtk_widget_add_events(area_playlist, GDK_BUTTON_PRESS_MASK |
                                       GDK_SCROLL_MASK |
                                       GDK_SMOOTH_SCROLL_MASK);
  g_signal_connect(area_playlist, "draw", G_CALLBACK(cb_dibujar_playlist), NULL);
  g_signal_connect(area_playlist, "button-press-event", G_CALLBACK(cb_playlist_press), NULL);
  g_signal_connect(area_playlist, "scroll-event", G_CALLBACK(cb_playlist_scroll), NULL);
  gtk_drag_dest_set(area_playlist, GTK_DEST_DEFAULT_ALL, NULL, 0, GDK_ACTION_COPY);
  {
    GtkTargetList *tl = gtk_target_list_new(NULL, 0);
    gtk_target_list_add_uri_targets(tl, 0);
    gtk_drag_dest_set_target_list(area_playlist, tl);
  }
  g_signal_connect(area_playlist, "drag-data-received", G_CALLBACK(cb_arrastre_recibido), NULL);

  crear_area_eq();

  /* Envolver los módulos para poder reordenarlos arrastrándolos */
  modulo_wrapper[0] = envolver_modulo(area_skin);
  modulo_wrapper[1] = envolver_modulo(area_eq);
  modulo_wrapper[2] = envolver_modulo(area_playlist);
  for (int i = 0; i < 3; i++)
    gtk_box_pack_start(GTK_BOX(caja_modulos), modulo_wrapper[i], FALSE, FALSE, 0);

  /* Todo lo de GTK se oculta cuando la skin clásica está activa */
  caja_gtk = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_box_pack_start(GTK_BOX(caja), caja_gtk, TRUE, TRUE, 0);

  etiqueta_pista = gtk_label_new("Sin canción");
  gtk_label_set_ellipsize(GTK_LABEL(etiqueta_pista), PANGO_ELLIPSIZE_END);
  gtk_widget_set_name(etiqueta_pista, "pista");
  gtk_box_pack_start(GTK_BOX(caja_gtk), etiqueta_pista, FALSE, FALSE, 0);

  /* Botones de la lista */
  GtkWidget *fila_botones = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *b_archivos = gtk_button_new_with_label("+ Archivos");
  GtkWidget *b_carpeta = gtk_button_new_with_label("+ Carpeta");
  GtkWidget *b_quitar = gtk_button_new_with_label("Quitar");
  GtkWidget *b_vaciar = gtk_button_new_with_label("Vaciar");
  gtk_box_pack_start(GTK_BOX(fila_botones), b_archivos, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila_botones), b_carpeta, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila_botones), b_quitar, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila_botones), b_vaciar, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(caja_gtk), fila_botones, FALSE, FALSE, 0);

  g_signal_connect(b_archivos, "clicked", G_CALLBACK(cb_agregar_archivos), NULL);
  g_signal_connect(b_carpeta, "clicked", G_CALLBACK(cb_agregar_carpeta), NULL);
  g_signal_connect(b_quitar, "clicked", G_CALLBACK(cb_quitar), NULL);
  g_signal_connect(b_vaciar, "clicked", G_CALLBACK(cb_vaciar), NULL);

  /* Segunda fila: biblioteca, modos y listas .m3u */
  GtkWidget *fila_modos = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *b_biblioteca = gtk_button_new_with_label("Media Library");
  b_repetir = gtk_toggle_button_new_with_label("Repetir");
  b_aleatorio = gtk_toggle_button_new_with_label("Aleatorio");
  GtkWidget *b_guardar = gtk_button_new_with_label("Guardar lista");
  GtkWidget *b_abrir = gtk_button_new_with_label("Abrir lista");
  GtkWidget *b_milk = gtk_button_new_with_label("Milkdrop");
  GtkWidget *b_vis = gtk_button_new_with_label("Visualizaciones");
  gtk_box_pack_start(GTK_BOX(fila_modos), b_biblioteca, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila_modos), b_repetir, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(fila_modos), b_aleatorio, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(fila_modos), b_guardar, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila_modos), b_abrir, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila_modos), b_milk, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(fila_modos), b_vis, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(caja_gtk), fila_modos, FALSE, FALSE, 0);

  g_signal_connect(b_biblioteca, "clicked", G_CALLBACK(cb_media_library), NULL);
  g_signal_connect(b_repetir, "toggled", G_CALLBACK(cb_repetir), NULL);
  g_signal_connect(b_aleatorio, "toggled", G_CALLBACK(cb_aleatorio), NULL);
  g_signal_connect(b_guardar, "clicked", G_CALLBACK(guardar_lista), NULL);
  g_signal_connect(b_abrir, "clicked", G_CALLBACK(abrir_lista), NULL);
  g_signal_connect(b_milk, "clicked", G_CALLBACK(cb_milkdrop), NULL);
  g_signal_connect(b_vis, "clicked", G_CALLBACK(cb_visualizaciones), NULL);

  /* Buscador */
  entrada_buscar = gtk_search_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(entrada_buscar), "Buscar en la lista...");
  gtk_box_pack_start(GTK_BOX(caja_gtk), entrada_buscar, FALSE, FALSE, 0);
  g_signal_connect(entrada_buscar, "search-changed", G_CALLBACK(cb_buscar), NULL);

  /* Lista */
     modelo = gtk_list_store_new(N_COLUMNAS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
                              G_TYPE_STRING, G_TYPE_STRING);
  filtro = GTK_TREE_MODEL_FILTER(gtk_tree_model_filter_new(GTK_TREE_MODEL(modelo), NULL));
  gtk_tree_model_filter_set_visible_func(filtro, es_visible, NULL, NULL);

  vista = gtk_tree_view_new_with_model(GTK_TREE_MODEL(filtro));
  gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(vista), FALSE);
  GtkCellRenderer *rend = gtk_cell_renderer_text_new();
  GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(
      "Título", rend, "text", COL_TITULO, NULL);
  gtk_tree_view_append_column(GTK_TREE_VIEW(vista), col);
  g_signal_connect(vista, "row-activated", G_CALLBACK(cb_fila_activada), NULL);

  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                 GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_container_add(GTK_CONTAINER(scroll), vista);
  gtk_box_pack_start(GTK_BOX(caja_gtk), scroll, TRUE, TRUE, 0);

  /* Controles normales (se ocultan cuando hay skin) */
  caja_normal = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);

  etiqueta_tiempo = gtk_label_new("0:00 / 0:00");
  gtk_widget_set_name(etiqueta_tiempo, "tiempo");
  gtk_box_pack_start(GTK_BOX(caja_normal), etiqueta_tiempo, FALSE, FALSE, 0);

  escala_pos = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1000, 1);
  gtk_scale_set_draw_value(GTK_SCALE(escala_pos), FALSE);
  gtk_range_set_increments(GTK_RANGE(escala_pos), 10, 100);
  gtk_box_pack_start(GTK_BOX(caja_normal), escala_pos, FALSE, FALSE, 0);
  g_signal_connect(escala_pos, "change-value", G_CALLBACK(cb_cambiar_posicion), NULL);

  GtkWidget *fila_control = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *b_prev = gtk_button_new_with_label("⏮");
  boton_play = gtk_button_new_with_label("▶  Reproducir");
  GtkWidget *b_stop = gtk_button_new_with_label("⏹");
  GtkWidget *b_next = gtk_button_new_with_label("⏭");
  gtk_box_pack_start(GTK_BOX(fila_control), b_prev, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(fila_control), boton_play, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila_control), b_stop, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(fila_control), b_next, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(caja_normal), fila_control, FALSE, FALSE, 0);

  g_signal_connect(b_prev, "clicked", G_CALLBACK(cb_anterior), NULL);
  g_signal_connect(boton_play, "clicked", G_CALLBACK(cb_play_pausa), NULL);
  g_signal_connect(b_stop, "clicked", G_CALLBACK(cb_parar), NULL);
  g_signal_connect(b_next, "clicked", G_CALLBACK(cb_siguiente), NULL);

  GtkWidget *fila_vol = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *l_vol = gtk_label_new("Volumen");
  escala_vol = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
  gtk_scale_set_draw_value(GTK_SCALE(escala_vol), FALSE);
  gtk_range_set_value(GTK_RANGE(escala_vol), 80);
  gtk_box_pack_start(GTK_BOX(fila_vol), l_vol, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(fila_vol), escala_vol, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(caja_normal), fila_vol, FALSE, FALSE, 0);
  g_signal_connect(escala_vol, "value-changed", G_CALLBACK(cb_volumen), NULL);

  gtk_box_pack_start(GTK_BOX(caja_gtk), caja_normal, FALSE, FALSE, 0);

  /* Pie con la skin */
  GtkWidget *fila_skin = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  boton_skin = gtk_button_new_with_label("Cargar skin .wsz...");
  GtkWidget *b_eq = gtk_button_new_with_label("Ecualizador");
  GtkWidget *b_audio = gtk_button_new_with_label("Audio...");
  gtk_box_pack_start(GTK_BOX(fila_skin), boton_skin, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(fila_skin), b_eq, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(fila_skin), b_audio, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(caja_gtk), fila_skin, FALSE, FALSE, 0);
  g_signal_connect(boton_skin, "clicked", G_CALLBACK(cb_cargar_skin_dialogo), NULL);
  g_signal_connect(b_eq, "clicked", G_CALLBACK(cb_mostrar_eq), NULL);
  g_signal_connect(b_audio, "clicked", G_CALLBACK(cb_audio_dialogo), NULL);

  cargar_css();
}

/* Skin que viaja junto al programa: <carpeta del binario>/<nombre> */
static gchar *skin_junto_al_binario(void)
{
  GError *e = NULL;
  gchar *exe = g_file_read_link("/proc/self/exe", &e);
  if (!exe) {
    if (e)
      g_error_free(e);
    return NULL;
  }
  gchar *dir = g_path_get_dirname(exe);

  /* Primero la skin Bento verde/azul de ARIA; si no está, la Bento clásica,
     la original de Aria Player y luego la de ARIA */
  static const char *nombres[] = {"bento.wsz", NULL};
  gchar *ruta = NULL;
  for (int i = 0; nombres[i]; i++) {
    gchar *prueba = g_build_filename(dir, nombres[i], NULL);
    if (g_file_test(prueba, G_FILE_TEST_IS_REGULAR)) {
      ruta = prueba;
      break;
    }
    g_free(prueba);
  }

  g_free(exe);
  g_free(dir);
  return ruta;
}

/* ---------------- Atajos globales con X11 (Ctrl+Alt) ---------------- */
static int ignorar_error_x(Display *dpy, XErrorEvent *ev)
{
  (void)dpy;
  (void)ev;
  return 0;
}

static GdkFilterReturn filtro_atajos(GdkXEvent *xev, GdkEvent *ev,
                                     gpointer datos)
{
  (void)ev;
  (void)datos;
  XEvent *x = (XEvent *)xev;
  if (x->type != KeyPress)
    return GDK_FILTER_CONTINUE;
  KeySym ks = XLookupKeysym(&x->xkey, 0);
  switch (ks) {
    case XK_p:
      cb_play_pausa(NULL, NULL);
      return GDK_FILTER_REMOVE;
    case XK_n:
      cb_siguiente(NULL, NULL);
      return GDK_FILTER_REMOVE;
    case XK_b:
      cb_anterior(NULL, NULL);
      return GDK_FILTER_REMOVE;
    case XK_m:
      alternar_silencio();
      return GDK_FILTER_REMOVE;
    case XK_l:
      cb_mostrar_eq(NULL, NULL);
      return GDK_FILTER_REMOVE;
    case XK_k:
      mostrar_karaoke(NULL, NULL);
      return GDK_FILTER_REMOVE;
    case XK_v:
      cb_milkdrop(NULL, NULL);
      return GDK_FILTER_REMOVE;
    default:
      return GDK_FILTER_CONTINUE;
  }
}

static void instalar_atajos_globales(void)
{
  GdkDisplay *gd = gdk_display_get_default();
  if (!gd || !GDK_IS_X11_DISPLAY(gd))
    return;
  Display *dpy = GDK_DISPLAY_XDISPLAY(gd);
  XSetErrorHandler(ignorar_error_x);
  KeySym teclas[] = {XK_p, XK_n, XK_b, XK_m, XK_l, XK_k, XK_v};
  guint modos[] = {
    ControlMask | Mod1Mask,
    ControlMask | Mod1Mask | LockMask,
    ControlMask | Mod1Mask | Mod2Mask,
    ControlMask | Mod1Mask | LockMask | Mod2Mask
  };
  Window raiz = DefaultRootWindow(dpy);
  for (guint i = 0; i < G_N_ELEMENTS(teclas); i++) {
    KeyCode kc = XKeysymToKeycode(dpy, teclas[i]);
    if (!kc)
      continue;
    for (guint m = 0; m < G_N_ELEMENTS(modos); m++)
      XGrabKey(dpy, kc, modos[m], raiz, True, GrabModeAsync, GrabModeAsync);
  }
  gdk_window_add_filter(NULL, filtro_atajos, NULL);
  XFlush(dpy);
}

int main(int argc, char **argv)
{
  char **archivos = g_new0(char *, argc + 1);
  int n_archivos = 0;
  const char *ruta_skin = NULL;
  const char *karaoke_url = NULL;

  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--autotest") == 0)
      modo_autotest = TRUE;
    else if (strcmp(argv[i], "--skin") == 0 && i + 1 < argc)
      ruta_skin = argv[++i];
    else if (strcmp(argv[i], "--karaoke-youtube") == 0 && i + 1 < argc)
      karaoke_url = argv[++i];
    else
      archivos[n_archivos++] = argv[i];
  }

  gtk_init(&argc, &argv);
  construir_ventana();
  if (!modo_autotest)
    crear_bandeja();
  memset(&skin, 0, sizeof(skin));

  if (cargar_gstreamer()) {
    GError *err = NULL;
    fn_gst_init(NULL, NULL);
    playbin = fn_parse_launch("playbin", &err);
    if (!playbin && err) {
      g_printerr("No pude crear el reproductor: %s\n", err->message);
      g_error_free(err);
    }
    if (playbin) {
      g_object_set(playbin, "volume", 0.8, NULL);
      g_signal_connect(playbin, "about-to-finish", G_CALLBACK(al_terminar_pista), NULL);
      crear_cadena_audio();
      preparar_video();
      bus_gst = fn_get_bus ? fn_get_bus(playbin) : NULL;
    }
  } else {
    g_printerr("Aviso: no encontré libgstreamer-1.0.so.0\n");
  }

  for (int i = 0; i < n_archivos; i++) {
    if (strstr(archivos[i], "://") || url_es_youtube(archivos[i]))
      anadir_url(archivos[i]);
    else
      agregar_ruta(archivos[i]);
  }

  g_timeout_add(250, cb_reloj, NULL);

  gtk_widget_show_all(ventana);
  gtk_widget_hide(area_skin);
  gtk_widget_hide(area_playlist);
  if (modulo_wrapper[1]) gtk_widget_hide(modulo_wrapper[1]);

  gchar *skin_auto = NULL;
  if (!ruta_skin) {
    skin_auto = skin_junto_al_binario();
    ruta_skin = skin_auto;
  }
  if (ruta_skin) {
    gboolean es_moderna = g_str_has_suffix(ruta_skin, ".wal") ||
                          g_str_has_suffix(ruta_skin, ".WAL") ||
                          g_file_test(ruta_skin, G_FILE_TEST_IS_DIR);
    if (es_moderna)
      moderno_aplicar(ruta_skin);
    else
      skin_aplicar(ruta_skin);
  }
  g_free(skin_auto);
  cargar_estado();

  instalar_atajos_globales();

  if (karaoke_url)
    descargar_karaoke(karaoke_url);

  if (!reproduciendo && !lista_vacia()) {
    GtkTreeIter primera;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(filtro), &primera))
      reproducir_fila(&primera);
  }

  gtk_main();

  if (playbin) {
    fn_set_state(playbin, GST_STATE_NULL);
    g_object_unref(playbin);
  }

  if (lib_gst)
    dlclose(lib_gst);

  skin_liberar();
  if (prov_skin) {
    gtk_style_context_remove_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(prov_skin));
    g_object_unref(prov_skin);
    prov_skin = NULL;
  }

  g_free(archivos);
  g_free(uri_actual);
  g_free(titulo_actual);
  g_free(ultimo_error_uri);
  return codigo_salida;
}
