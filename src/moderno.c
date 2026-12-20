/* Motor mínimo de skins modernas de Aria Player (Wasabi XML / .wal).
 * Soporta lo que usa el reproductor: grupos, capas, botones, estados,
 * textos y deslizadores. No ejecuta scripts MAKI: las acciones de los
 * botones se leen del atributo action.
 */
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "moderno.h"

typedef struct Nodo Nodo;
struct Nodo {
  gchar *tag;
  GHashTable *at;
  GPtrArray *hijos;
  gchar *texto;
};

typedef struct {
  gchar *file;
  int x, y, w, h;
  GdkPixbuf *pb;
} Bmp;

typedef struct {
  int tipo; /* 0 capa, 1 botón, 2 estado, 3 texto, 4 deslizador */
  double x, y, w, h;
  GdkPixbuf *pb;
  GdkPixbuf *thumb;
  gchar *accion;
  gchar *texto_id;
  gchar *defecto;
  GdkRGBA color;
  int tam;
  int centrado;
  gchar *bmp_stop, *bmp_play, *bmp_pause;
} Elem;

struct _Moderno {
  gchar *raiz;
  gchar *temp;
  gchar *nombre;
  int ancho, alto;
  GHashTable *bitmaps;
  GHashTable *colores;
  GHashTable *grupos;
  GHashTable *archivos;
  GPtrArray *raices;
  GPtrArray *elementos;
};

/* ---------------- Árbol XML ---------------- */

typedef struct {
  Nodo *raiz;
  GPtrArray *pila;
} Pctx;

static void nodo_liberar(Nodo *n)
{
  if (!n)
    return;
  g_free(n->tag);
  g_free(n->texto);
  g_hash_table_destroy(n->at);
  for (guint i = 0; i < n->hijos->len; i++)
    nodo_liberar(g_ptr_array_index(n->hijos, i));
  g_ptr_array_free(n->hijos, TRUE);
  g_free(n);
}

static void xml_inicio(GMarkupParseContext *c, const gchar *nombre,
                       const gchar **nombres, const gchar **valores,
                       gpointer datos, GError **error)
{
  (void)c;
  (void)error;
  Pctx *p = datos;
  Nodo *n = g_new0(Nodo, 1);
  n->tag = g_strdup(nombre);
  n->at = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  n->hijos = g_ptr_array_new();
  for (int i = 0; nombres && nombres[i]; i++) {
    gchar *k = g_ascii_strdown(nombres[i], -1);
    g_hash_table_insert(n->at, k, g_strdup(valores[i]));
  }
  if (p->pila->len > 0) {
    Nodo *padre = g_ptr_array_index(p->pila, p->pila->len - 1);
    g_ptr_array_add(padre->hijos, n);
  } else {
    p->raiz = n;
  }
  g_ptr_array_add(p->pila, n);
}

static void xml_fin(GMarkupParseContext *c, const gchar *nombre,
                    gpointer datos, GError **error)
{
  (void)c;
  (void)nombre;
  (void)error;
  Pctx *p = datos;
  if (p->pila->len > 0)
    g_ptr_array_remove_index(p->pila, p->pila->len - 1);
}

static void xml_texto(GMarkupParseContext *c, const gchar *texto, gsize len,
                      gpointer datos, GError **error)
{
  (void)c;
  (void)error;
  Pctx *p = datos;
  if (p->pila->len == 0)
    return;
  Nodo *n = g_ptr_array_index(p->pila, p->pila->len - 1);
  gchar *t = g_strndup(texto, len);
  gchar *u = g_strconcat(n->texto ? n->texto : "", t, NULL);
  g_free(n->texto);
  n->texto = u;
  g_free(t);
}

static Nodo *leer_xml(const char *ruta)
{
  gchar *datos = NULL;
  gsize largo = 0;
  if (!g_file_get_contents(ruta, &datos, &largo, NULL))
    return NULL;

  /* Los archivos de Wasabi pueden tener varios elementos en el nivel de
     arriba y una declaración XML. Se quita la declaración y se envuelve todo
     en un nodo raíz para que GMarkup lo acepte. */
  gchar *ini = datos;
  if ((guchar)ini[0] == 0xEF && (guchar)ini[1] == 0xBB && (guchar)ini[2] == 0xBF)
    ini += 3;
  gchar *decl = strstr(ini, "<?xml");
  gchar *cuerpo = g_strdup(ini);
  if (decl && decl - ini < 3) {
    gchar *fin = strstr(decl, "?>");
    if (fin) {
      g_free(cuerpo);
      cuerpo = g_strdup(fin + 2);
    }
  }
  gchar *envuelto = g_strconcat("<raiz>", cuerpo, "</raiz>", NULL);
  g_free(cuerpo);
  g_free(datos);

  Pctx p = {0};
  p.pila = g_ptr_array_new();
  GMarkupParser parser = { xml_inicio, xml_fin, xml_texto, NULL, NULL };
  GMarkupParseContext *c = g_markup_parse_context_new(&parser, 0, &p, NULL);
  g_markup_parse_context_parse(c, envuelto, (gssize)strlen(envuelto), NULL);
  g_markup_parse_context_end_parse(c, NULL);
  g_markup_parse_context_free(c);
  g_free(envuelto);
  g_ptr_array_free(p.pila, TRUE);
  return p.raiz;
}

static const gchar *at(Nodo *n, const char *clave)
{
  return n ? g_hash_table_lookup(n->at, clave) : NULL;
}

static double num(Nodo *n, const char *clave, double defecto)
{
  const gchar *v = at(n, clave);
  return v ? g_ascii_strtod(v, NULL) : defecto;
}

static gboolean flag(Nodo *n, const char *clave)
{
  const gchar *v = at(n, clave);
  if (!v)
    return FALSE;
  return !g_str_equal(v, "0") && g_ascii_strcasecmp(v, "false") != 0;
}

/* ---------------- Carga de la skin ---------------- */

static void incluir_archivos(Moderno *m, Nodo *n, const char *dir,
                             GHashTable *vistos);

static void cargar_xml(Moderno *m, const char *rel, GHashTable *vistos)
{
  if (g_hash_table_contains(vistos, rel))
    return;
  g_hash_table_add(vistos, g_strdup(rel));

  gchar *ruta = g_build_filename(m->raiz, rel, NULL);
  Nodo *r = leer_xml(ruta);
  g_free(ruta);
  if (!r)
    return;

  g_ptr_array_add(m->raices, r);
  gchar *dir = g_path_get_dirname(rel);
  incluir_archivos(m, r, dir, vistos);
  g_free(dir);
}

static void incluir_archivos(Moderno *m, Nodo *n, const char *dir,
                             GHashTable *vistos)
{
  for (guint i = 0; i < n->hijos->len; i++) {
    Nodo *h = g_ptr_array_index(n->hijos, i);
    if (!g_ascii_strcasecmp(h->tag, "include")) {
      const gchar *f = at(h, "file");
      if (!f)
        continue;
      gchar *cerca = g_strcmp0(dir, ".") == 0 ? g_strdup(f)
                                              : g_build_filename(dir, f, NULL);
      gchar *prueba = g_build_filename(m->raiz, cerca, NULL);
      if (g_file_test(prueba, G_FILE_TEST_IS_REGULAR)) {
        cargar_xml(m, cerca, vistos);
      } else {
        cargar_xml(m, f, vistos);
      }
      g_free(prueba);
      g_free(cerca);
    } else {
      incluir_archivos(m, h, dir, vistos);
    }
  }
}

static void recoger(Moderno *m, Nodo *n)
{
  if (!g_ascii_strcasecmp(n->tag, "bitmap")) {
    const gchar *id = at(n, "id");
    const gchar *file = at(n, "file");
    if (id && file) {
      Bmp *b = g_new0(Bmp, 1);
      b->file = g_strdup(file);
      b->x = (int)num(n, "x", 0);
      b->y = (int)num(n, "y", 0);
      b->w = (int)num(n, "w", 0);
      b->h = (int)num(n, "h", 0);
      gchar *k = g_ascii_strdown(id, -1);
      g_hash_table_insert(m->bitmaps, k, b);
    }
  } else if (!g_ascii_strcasecmp(n->tag, "color")) {
    const gchar *id = at(n, "id");
    const gchar *val = at(n, "value");
    if (id && val) {
      GdkRGBA *c = g_new0(GdkRGBA, 1);
      int r = 255, g = 255, b = 255;
      if (val[0] == '#') {
        gdk_rgba_parse(c, val);
      } else if (sscanf(val, "%d,%d,%d", &r, &g, &b) == 3) {
        c->red = r / 255.0;
        c->green = g / 255.0;
        c->blue = b / 255.0;
        c->alpha = 1.0;
      } else {
        c->red = c->green = c->blue = c->alpha = 1.0;
      }
      gchar *k = g_ascii_strdown(id, -1);
      g_hash_table_insert(m->colores, k, c);
    }
  } else if (!g_ascii_strcasecmp(n->tag, "groupdef")) {
    const gchar *id = at(n, "id");
    if (id) {
      gchar *k = g_ascii_strdown(id, -1);
      g_hash_table_insert(m->grupos, k, n);
    }
  }
  for (guint i = 0; i < n->hijos->len; i++)
    recoger(m, g_ptr_array_index(n->hijos, i));
}

static Bmp *buscar_bitmap(Moderno *m, const char *id)
{
  if (!id)
    return NULL;
  gchar *k = g_ascii_strdown(id, -1);
  Bmp *b = g_hash_table_lookup(m->bitmaps, k);
  g_free(k);
  return b;
}

/* Las skins vienen de Windows, que no distingue mayúsculas: si el nombre
   exacto no existe, se busca la misma carpeta sin distinguir mayúsculas. */
static gchar *ruta_sin_mayusculas(Moderno *m, const char *file)
{
  gchar *ruta = g_build_filename(m->raiz, file, NULL);
  if (g_file_test(ruta, G_FILE_TEST_IS_REGULAR))
    return ruta;
  g_free(ruta);

  gchar *dirrel = g_path_get_dirname(file);
  gchar *base = g_path_get_basename(file);
  gchar *dir = g_build_filename(m->raiz, dirrel, NULL);
  gchar *hallado = NULL;
  GDir *d = g_dir_open(dir, 0, NULL);
  if (d) {
    const gchar *n;
    while ((n = g_dir_read_name(d)) != NULL) {
      if (g_ascii_strcasecmp(n, base) == 0) {
        hallado = g_build_filename(dir, n, NULL);
        break;
      }
    }
    g_dir_close(d);
  }
  g_free(dir);
  g_free(dirrel);
  g_free(base);
  return hallado;
}

static GdkPixbuf *pixbuf_archivo(Moderno *m, const char *file)
{
  GdkPixbuf *pb = g_hash_table_lookup(m->archivos, file);
  if (pb)
    return pb;
  gchar *ruta = ruta_sin_mayusculas(m, file);
  if (!ruta)
    return NULL;
  pb = gdk_pixbuf_new_from_file(ruta, NULL);
  g_free(ruta);
  if (pb)
    g_hash_table_insert(m->archivos, g_strdup(file), pb);
  return pb;
}

static GdkPixbuf *pixbuf_bitmap(Moderno *m, Bmp *b)
{
  if (!b)
    return NULL;
  if (b->pb)
    return b->pb;
  GdkPixbuf *full = pixbuf_archivo(m, b->file);
  if (!full)
    return NULL;
  int fw = gdk_pixbuf_get_width(full);
  int fh = gdk_pixbuf_get_height(full);
  int x = b->x, y = b->y, w = b->w, h = b->h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (w <= 0) w = fw - x;
  if (h <= 0) h = fh - y;
  if (x + w > fw) w = fw - x;
  if (y + h > fh) h = fh - y;
  if (w <= 0 || h <= 0)
    return NULL;
  b->pb = gdk_pixbuf_new_subpixbuf(full, x, y, w, h);
  return b->pb;
}

static void color_de(Moderno *m, const char *id, GdkRGBA *salida)
{
  salida->red = salida->green = salida->blue = salida->alpha = 1.0;
  if (!id)
    return;
  gchar *k = g_ascii_strdown(id, -1);
  GdkRGBA *c = g_hash_table_lookup(m->colores, k);
  g_free(k);
  if (c)
    *salida = *c;
}

static Elem *nuevo_elemento(Moderno *m, int tipo)
{
  Elem *e = g_new0(Elem, 1);
  e->tipo = tipo;
  e->color.red = e->color.green = e->color.blue = e->color.alpha = 1.0;
  e->tam = 12;
  g_ptr_array_add(m->elementos, e);
  return e;
}

static void construir_hijos(Moderno *m, Nodo *padre,
                            double px, double py, double pw, double ph)
{
  for (guint i = 0; i < padre->hijos->len; i++) {
    Nodo *n = g_ptr_array_index(padre->hijos, i);
    if (at(n, "visible") && !flag(n, "visible"))
      continue;

    if (!g_ascii_strcasecmp(n->tag, "group")) {
      const gchar *id = at(n, "id");
      if (!id)
        continue;
      gchar *k = g_ascii_strdown(id, -1);
      Nodo *gd = g_hash_table_lookup(m->grupos, k);
      g_free(k);
      if (!gd)
        continue;

      double w = at(n, "w") ? num(n, "w", 0) : num(gd, "w", 0);
      double h = at(n, "h") ? num(n, "h", 0) : num(gd, "h", 0);
      if (!at(n, "w") && !at(gd, "w")) w = pw;
      if (!at(n, "h") && !at(gd, "h")) h = ph;
      if (flag(n, "relatw") || flag(gd, "relatw")) w = pw + w;
      if (flag(n, "relath") || flag(gd, "relath")) h = ph + h;
      if (w <= 0) w = pw;
      if (h <= 0) h = ph;

      double ax = flag(n, "relatx") ? px + pw + num(n, "x", 0) : px + num(n, "x", 0);
      double ay = flag(n, "relaty") ? py + ph + num(n, "y", 0) : py + num(n, "y", 0);
      construir_hijos(m, gd, ax, ay, w, h);
      continue;
    }

    if (!g_ascii_strcasecmp(n->tag, "layer")) {
      Bmp *b = buscar_bitmap(m, at(n, "image"));
      GdkPixbuf *pb = pixbuf_bitmap(m, b);
      if (!pb)
        continue;
      Elem *e = nuevo_elemento(m, 0);
      e->pb = pb;
      e->x = flag(n, "relatx") ? px + pw + num(n, "x", 0) : px + num(n, "x", 0);
      e->y = flag(n, "relaty") ? py + ph + num(n, "y", 0) : py + num(n, "y", 0);
      double w = at(n, "w") ? num(n, "w", 0) : gdk_pixbuf_get_width(pb);
      double h = at(n, "h") ? num(n, "h", 0) : gdk_pixbuf_get_height(pb);
      if (at(n, "w") && flag(n, "relatw")) w = pw + w;
      if (at(n, "h") && flag(n, "relath")) h = ph + h;
      if (w <= 0 || h <= 0)
        continue;
      e->w = w;
      e->h = h;
      continue;
    }

    if (!g_ascii_strcasecmp(n->tag, "button") ||
        !g_ascii_strcasecmp(n->tag, "togglebutton")) {
      const gchar *img = at(n, "image");
      if (!img) img = at(n, "downimage");
      GdkPixbuf *pb = pixbuf_bitmap(m, buscar_bitmap(m, img));
      if (!pb)
        continue;
      Elem *e = nuevo_elemento(m, 1);
      e->pb = pb;
      e->x = flag(n, "relatx") ? px + pw + num(n, "x", 0) : px + num(n, "x", 0);
      e->y = flag(n, "relaty") ? py + ph + num(n, "y", 0) : py + num(n, "y", 0);
      e->w = gdk_pixbuf_get_width(pb);
      e->h = gdk_pixbuf_get_height(pb);
      e->accion = g_strdup(at(n, "action"));
      continue;
    }

    if (!g_ascii_strcasecmp(n->tag, "status")) {
      Elem *e = nuevo_elemento(m, 2);
      e->x = flag(n, "relatx") ? px + pw + num(n, "x", 0) : px + num(n, "x", 0);
      e->y = flag(n, "relaty") ? py + ph + num(n, "y", 0) : py + num(n, "y", 0);
      e->w = num(n, "w", 0);
      e->h = num(n, "h", 0);
      e->bmp_stop = g_strdup(at(n, "stopbitmap"));
      e->bmp_play = g_strdup(at(n, "playbitmap"));
      e->bmp_pause = g_strdup(at(n, "pausebitmap"));
      GdkPixbuf *pb = pixbuf_bitmap(m, buscar_bitmap(m, e->bmp_stop));
      if (pb) {
        if (e->w <= 0) e->w = gdk_pixbuf_get_width(pb);
        if (e->h <= 0) e->h = gdk_pixbuf_get_height(pb);
      }
      continue;
    }

    if (!g_ascii_strcasecmp(n->tag, "text") ||
        !g_ascii_strcasecmp(n->tag, "songticker")) {
      Elem *e = nuevo_elemento(m, 3);
      e->x = flag(n, "relatx") ? px + pw + num(n, "x", 0) : px + num(n, "x", 0);
      e->y = flag(n, "relaty") ? py + ph + num(n, "y", 0) : py + num(n, "y", 0);
      double w = at(n, "w") ? num(n, "w", 0) : pw - num(n, "x", 0);
      if (at(n, "w") && flag(n, "relatw")) w = pw + w;
      double h = at(n, "h") ? num(n, "h", 0) : 20;
      if (at(n, "h") && flag(n, "relath")) h = ph + h;
      e->w = w > 0 ? w : 80;
      e->h = h > 0 ? h : 20;
      e->texto_id = g_strdup(at(n, "id"));
      e->defecto = g_strdup(at(n, "default"));
      e->tam = (int)num(n, "fontsize", 0);
      if (e->tam <= 0)
        e->tam = 12;
      e->centrado = at(n, "align") && !g_ascii_strcasecmp(at(n, "align"), "center");
      color_de(m, at(n, "color"), &e->color);
      continue;
    }

    if (!g_ascii_strcasecmp(n->tag, "slider")) {
      Elem *e = nuevo_elemento(m, 4);
      e->x = flag(n, "relatx") ? px + pw + num(n, "x", 0) : px + num(n, "x", 0);
      e->y = flag(n, "relaty") ? py + ph + num(n, "y", 0) : py + num(n, "y", 0);
      double w = at(n, "w") ? num(n, "w", 0) : 0;
      double h = at(n, "h") ? num(n, "h", 0) : 0;
      if (at(n, "w") && flag(n, "relatw")) w = pw + w;
      if (at(n, "h") && flag(n, "relath")) h = ph + h;
      e->w = w;
      e->h = h;
      e->accion = g_strdup(at(n, "action"));
      e->thumb = pixbuf_bitmap(m, buscar_bitmap(m, at(n, "thumb")));
      continue;
    }
  }
}

/* ---------------- Dibujo ---------------- */

static void pintar_pixbuf(cairo_t *cr, GdkPixbuf *pb,
                          double x, double y, double w, double h)
{
  int pw = gdk_pixbuf_get_width(pb);
  int ph = gdk_pixbuf_get_height(pb);
  if (pw <= 0 || ph <= 0 || w <= 0 || h <= 0)
    return;
  cairo_save(cr);
  cairo_translate(cr, x, y);
  cairo_scale(cr, w / pw, h / ph);
  gdk_cairo_set_source_pixbuf(cr, pb, 0, 0);
  cairo_paint(cr);
  cairo_restore(cr);
}

static const char *texto_de(Elem *e, const ModernoEstado *st)
{
  if (e->texto_id) {
    if (!g_ascii_strcasecmp(e->texto_id, "timer"))
      return st->tiempo ? st->tiempo : "0:00";
    if (!g_ascii_strcasecmp(e->texto_id, "songticker"))
      return st->titulo ? st->titulo : "";
    if (!g_ascii_strcasecmp(e->texto_id, "infoticker"))
      return "";
    if (!g_ascii_strcasecmp(e->texto_id, "bitrate") ||
        !g_ascii_strcasecmp(e->texto_id, "frequency"))
      return "";
  }
  return e->defecto ? e->defecto : "";
}

static void dibujar_texto(cairo_t *cr, Elem *e, const char *texto)
{
  if (!texto)
    texto = "";
  PangoLayout *l = pango_cairo_create_layout(cr);
  PangoFontDescription *fd = pango_font_description_new();
  pango_font_description_set_family(fd, "Sans");
  pango_font_description_set_absolute_size(fd, e->tam * PANGO_SCALE);
  pango_layout_set_font_description(l, fd);
  pango_layout_set_text(l, texto, -1);
  pango_layout_set_width(l, (int)(e->w * PANGO_SCALE));
  pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
  pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
  pango_layout_set_alignment(l, e->centrado ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT);

  int tw = 0, th = 0;
  pango_layout_get_pixel_size(l, &tw, &th);
  double y = e->y + (e->h - th) / 2.0;
  cairo_set_source_rgba(cr, e->color.red, e->color.green, e->color.blue, 1.0);
  cairo_move_to(cr, e->x, y);
  pango_cairo_show_layout(cr, l);

  pango_font_description_free(fd);
  g_object_unref(l);
}

void moderno_dibujar(Moderno *m, cairo_t *cr, const ModernoEstado *st)
{
  if (!m || !cr || !st)
    return;
  cairo_save(cr);
  cairo_rectangle(cr, 0, 0, m->ancho, m->alto);
  cairo_clip(cr);

  /* Primero las imágenes y después los textos: algunos skins pintan
     capas de brillo encima de los textos y los taparían. */
  for (int pasada = 0; pasada < 2; pasada++) {
    for (guint i = 0; i < m->elementos->len; i++) {
      Elem *e = g_ptr_array_index(m->elementos, i);
      if ((pasada == 0) == (e->tipo == 3))
        continue;
      switch (e->tipo) {
        case 0:
        case 1:
          pintar_pixbuf(cr, e->pb, e->x, e->y, e->w, e->h);
          break;
        case 2: {
          const char *id = st->estado == 1 ? e->bmp_play :
                           (st->estado == 2 ? e->bmp_pause : e->bmp_stop);
          GdkPixbuf *pb = pixbuf_bitmap(m, buscar_bitmap(m, id));
          if (pb)
            pintar_pixbuf(cr, pb, e->x, e->y, e->w, e->h);
          break;
        }
        case 3:
          dibujar_texto(cr, e, texto_de(e, st));
          break;
        case 4: {
          int seek = e->accion && !g_ascii_strcasecmp(e->accion, "seek");
          double f = seek ? st->fraccion : st->volumen;
          if (f < 0) f = 0;
          if (f > 1) f = 1;
          if (!e->thumb)
            break;
          int tw = gdk_pixbuf_get_width(e->thumb);
          int th = gdk_pixbuf_get_height(e->thumb);
          double x = e->x + f * (e->w - tw);
          double y = e->y + (e->h - th) / 2.0;
          pintar_pixbuf(cr, e->thumb, x, y, tw, th);
          break;
        }
      }
    }
  }
  cairo_restore(cr);
}

/* ---------------- Pulsaciones ---------------- */

static gboolean dentro(Elem *e, double x, double y)
{
  return x >= e->x && y >= e->y && x < e->x + e->w && y < e->y + e->h;
}

static Elem *slider_de(Moderno *m, const char *accion)
{
  if (!accion)
    return NULL;
  for (guint i = 0; i < m->elementos->len; i++) {
    Elem *e = g_ptr_array_index(m->elementos, i);
    if (e->tipo == 4 && e->accion && !g_ascii_strcasecmp(e->accion, accion))
      return e;
  }
  return NULL;
}

double moderno_fraccion(Moderno *m, const char *accion, double x)
{
  Elem *e = slider_de(m, accion);
  if (!e || e->w <= 0)
    return 0;
  double f = (x - e->x) / e->w;
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  return f;
}

gboolean moderno_toque(Moderno *m, double x, double y, ToqueModerno *t)
{
  if (!m || !t)
    return FALSE;
  for (gint i = (gint)m->elementos->len - 1; i >= 0; i--) {
    Elem *e = g_ptr_array_index(m->elementos, i);
    if (e->tipo == 0 || !dentro(e, x, y))
      continue;
    if (e->tipo == 4) {
      t->slider = TRUE;
      t->accion = e->accion;
      t->fraccion = moderno_fraccion(m, e->accion, x);
      return e->accion != NULL;
    }
    if (e->accion) {
      t->slider = FALSE;
      t->accion = e->accion;
      t->fraccion = 0;
      return TRUE;
    }
  }
  return FALSE;
}

/* ---------------- Carga ---------------- */

static Nodo *buscar_nodo(Nodo *n, const char *tag)
{
  if (!g_ascii_strcasecmp(n->tag, tag))
    return n;
  for (guint i = 0; i < n->hijos->len; i++) {
    Nodo *r = buscar_nodo(g_ptr_array_index(n->hijos, i), tag);
    if (r)
      return r;
  }
  return NULL;
}

static gchar *nombre_skin(Moderno *m)
{
  for (guint i = 0; i < m->raices->len; i++) {
    Nodo *info = buscar_nodo(g_ptr_array_index(m->raices, i), "skininfo");
    if (!info)
      continue;
    Nodo *nom = buscar_nodo(info, "name");
    if (nom && nom->texto) {
      gchar *t = g_strstrip(g_strdup(nom->texto));
      if (*t)
        return t;
      g_free(t);
    }
  }
  return NULL;
}

static gchar *buscar_skin_xml(const char *dir, int nivel)
{
  gchar *prueba = g_build_filename(dir, "skin.xml", NULL);
  if (g_file_test(prueba, G_FILE_TEST_IS_REGULAR))
    return prueba;
  g_free(prueba);
  if (nivel <= 0)
    return NULL;
  GDir *d = g_dir_open(dir, 0, NULL);
  if (!d)
    return NULL;
  const gchar *n;
  gchar *hallado = NULL;
  while (!hallado && (n = g_dir_read_name(d)) != NULL) {
    if (n[0] == '.')
      continue;
    gchar *sub = g_build_filename(dir, n, NULL);
    if (g_file_test(sub, G_FILE_TEST_IS_DIR))
      hallado = buscar_skin_xml(sub, nivel - 1);
    g_free(sub);
  }
  g_dir_close(d);
  return hallado;
}

static void borrar_carpeta(const char *ruta)
{
  if (!ruta)
    return;
  gchar *argv[] = { "rm", "-rf", (gchar *)ruta, NULL };
  g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
}

Moderno *moderno_cargar(const char *ruta, gchar **error)
{
  if (error)
    *error = NULL;
  if (!ruta) {
    if (error) *error = g_strdup("ruta vacía");
    return NULL;
  }

  Moderno *m = g_new0(Moderno, 1);
  m->bitmaps = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  m->colores = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  m->grupos = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  m->archivos = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  m->raices = g_ptr_array_new();
  m->elementos = g_ptr_array_new();

  if (g_file_test(ruta, G_FILE_TEST_IS_DIR)) {
    m->raiz = g_strdup(ruta);
  } else {
    gchar *tmp = g_dir_make_tmp("aria_player_wal_XXXXXX", NULL);
    if (!tmp) {
      if (error) *error = g_strdup("no pude crear una carpeta temporal");
      moderno_liberar(m);
      return NULL;
    }
    gchar *argv[] = { "unzip", "-o", "-q", (gchar *)ruta, "-d", tmp, NULL };
    gint estado = -1;
    gboolean ok = g_spawn_sync(NULL, argv, NULL,
        G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
        NULL, NULL, NULL, NULL, &estado, NULL);
    if (!ok || estado != 0) {
      if (error) *error = g_strdup("no pude descomprimir el .wal. Instala 'unzip'.");
      borrar_carpeta(tmp);
      g_free(tmp);
      moderno_liberar(m);
      return NULL;
    }
    m->temp = tmp;
    m->raiz = g_strdup(tmp);
  }

  gchar *xml = buscar_skin_xml(m->raiz, 2);
  if (!xml) {
    if (error) *error = g_strdup("la skin no tiene skin.xml");
    moderno_liberar(m);
    return NULL;
  }

  gchar *rel = g_path_get_basename(xml);
  gchar *dirxml = g_path_get_dirname(xml);
  if (g_strcmp0(dirxml, m->raiz) != 0) {
    g_free(m->raiz);
    m->raiz = g_strdup(dirxml);
    g_free(rel);
    rel = g_strdup("skin.xml");
  }
  g_free(dirxml);
  g_free(xml);

  GHashTable *vistos = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  cargar_xml(m, rel, vistos);
  g_free(rel);
  g_hash_table_destroy(vistos);

  for (guint i = 0; i < m->raices->len; i++)
    recoger(m, g_ptr_array_index(m->raices, i));

  /* Nombre de la skin */
  m->nombre = nombre_skin(m);
  if (!m->nombre)
    m->nombre = g_strdup("skin moderna");

  /* Grupo raíz: el reproductor */
  Nodo *raizdef = NULL;
  const char *preferidos[] = { "player.main", "player.content.group", NULL };
  for (int i = 0; preferidos[i] && !raizdef; i++)
    raizdef = g_hash_table_lookup(m->grupos, preferidos[i]);
  if (!raizdef) {
    GHashTableIter it;
    gpointer clave, valor;
    g_hash_table_iter_init(&it, m->grupos);
    if (g_hash_table_iter_next(&it, &clave, &valor))
      raizdef = valor;
  }
  if (!raizdef) {
    if (error) *error = g_strdup("la skin no tiene grupos");
    moderno_liberar(m);
    return NULL;
  }

  /* Ancho de referencia: el del layout */
  double ancho = 354;
  for (guint i = 0; i < m->raices->len; i++) {
    Nodo *r = g_ptr_array_index(m->raices, i);
    Nodo *lay = NULL;
    for (guint j = 0; j < r->hijos->len; j++) {
      Nodo *h = g_ptr_array_index(r->hijos, j);
      if (!g_ascii_strcasecmp(h->tag, "layout")) {
        lay = h;
        break;
      }
    }
    if (lay) {
      double w = num(lay, "w", 0);
      if (w <= 0) w = num(lay, "minimum_w", 0);
      if (w > 0) {
        ancho = w;
        break;
      }
    }
  }

  double alto = num(raizdef, "h", 0);
  if (alto <= 0)
    alto = 126;
  double rw = flag(raizdef, "relatw") ? ancho + num(raizdef, "w", 0) : num(raizdef, "w", ancho);
  if (rw <= 0)
    rw = ancho;

  m->ancho = (int)rw;
  m->alto = (int)alto;
  construir_hijos(m, raizdef, 0, 0, rw, alto);

  if (m->elementos->len == 0) {
    if (error) *error = g_strdup("la skin no tiene elementos que dibujar");
    moderno_liberar(m);
    return NULL;
  }
  return m;
}

void moderno_liberar(Moderno *m)
{
  if (!m)
    return;
  for (guint i = 0; i < m->elementos->len; i++) {
    Elem *e = g_ptr_array_index(m->elementos, i);
    g_free(e->accion);
    g_free(e->texto_id);
    g_free(e->defecto);
    g_free(e->bmp_stop);
    g_free(e->bmp_play);
    g_free(e->bmp_pause);
    g_free(e);
  }
  g_ptr_array_free(m->elementos, TRUE);
  for (guint i = 0; i < m->raices->len; i++)
    nodo_liberar(g_ptr_array_index(m->raices, i));
  g_ptr_array_free(m->raices, TRUE);
  g_hash_table_destroy(m->bitmaps);
  g_hash_table_destroy(m->colores);
  g_hash_table_destroy(m->grupos);
  g_hash_table_destroy(m->archivos);
  if (m->temp) {
    borrar_carpeta(m->temp);
    g_free(m->temp);
  }
  g_free(m->raiz);
  g_free(m->nombre);
  g_free(m);
}

int moderno_ancho(Moderno *m)
{
  return m ? m->ancho : 0;
}

int moderno_alto(Moderno *m)
{
  return m ? m->alto : 0;
}

const char *moderno_nombre(Moderno *m)
{
  return m ? m->nombre : "";
}
