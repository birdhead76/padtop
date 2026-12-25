// SPDX-License-Identifier: MIT
/*
 * GTK 3 module: touch behaves like on a tablet in file lists.
 *
 * Nemo has no touch support of its own; GTK 3 hands it a finger as a held left
 * mouse button, which selects and drags. For icon views and lists this module
 * holds the press back until it is clear what it is:
 *   tap         -> passed on unchanged (select, double tap opens)
 *   long press  -> right click at that place
 *   drag        -> scrolls the view
 * A mouse, touchpad or pen is not touched. Loaded with both
 * LD_PRELOAD (for the menu position) and GTK_MODULES; programs started from there
 * do not inherit it.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HOLD_MS 500
#define SLOP 14.0	/* logical pixels */

static enum { IDLE, PENDING, SCROLL, SWALLOW } state;
static GQueue held = G_QUEUE_INIT;
static guint hold_timer, fling_timer;
static GtkScrolledWindow *view;	/* weak */
static double startx, starty, starth, startv, lastx, lasty, vx, vy;
static guint32 last_time;
static gint64 fling_time;
static GtkMenu *menu;		/* weak, opened by a long press */
static GdkEvent *holding;	/* long press being delivered */
static gboolean debug;

static void set_view(GtkScrolledWindow *w)
{
	if (view)
		g_object_remove_weak_pointer(G_OBJECT(view), (gpointer *)&view);
	view = w;
	if (view)
		g_object_add_weak_pointer(G_OBJECT(view), (gpointer *)&view);
}

static void set_menu(GtkMenu *m)
{
	if (menu)
		g_object_remove_weak_pointer(G_OBJECT(menu), (gpointer *)&menu);
	menu = m;
	if (menu)
		g_object_add_weak_pointer(G_OBJECT(menu), (gpointer *)&menu);
}

static void drop_held(void)
{
	GdkEvent *e;

	while ((e = g_queue_pop_head(&held)))
		gdk_event_free(e);
	if (hold_timer)
		g_source_remove(hold_timer);
	hold_timer = 0;
}

static void flush_held(void)
{
	GQueue q = held;
	GdkEvent *e;

	g_queue_init(&held);
	if (hold_timer)
		g_source_remove(hold_timer);
	hold_timer = 0;
	while ((e = g_queue_pop_head(&q))) {
		gtk_main_do_event(e);
		gdk_event_free(e);
	}
}

static void scroll_to(double h, double v)
{
	GtkAdjustment *a;

	if (!view)
		return;
	a = gtk_scrolled_window_get_hadjustment(view);
	gtk_adjustment_set_value(a, h);	/* clamps */
	a = gtk_scrolled_window_get_vadjustment(view);
	gtk_adjustment_set_value(a, v);
}

static gboolean fling(gpointer data)
{
	gint64 now = g_get_monotonic_time();
	double dt = (now - fling_time) / 1000.0, decay = exp(-dt / 325.0);
	GtkAdjustment *h, *v;

	fling_time = now;
	if (!view || (fabs(vx) < 0.02 && fabs(vy) < 0.02)) {
		fling_timer = 0;
		return G_SOURCE_REMOVE;
	}
	h = gtk_scrolled_window_get_hadjustment(view);
	v = gtk_scrolled_window_get_vadjustment(view);
	scroll_to(gtk_adjustment_get_value(h) - vx * dt,
		  gtk_adjustment_get_value(v) - vy * dt);
	vx *= decay;
	vy *= decay;
	return G_SOURCE_CONTINUE;
}

static void forget_finger(void)
{
	if (holding)
		gdk_event_free(holding);
	holding = NULL;
}

static void click(const GdkEvent *from, GdkEventType type, guint button)
{
	GdkEvent *e = gdk_event_new(type);
	double x = 0, y = 0, xr = 0, yr = 0;

	gdk_event_get_coords(from, &x, &y);
	gdk_event_get_root_coords(from, &xr, &yr);
	e->button.window = g_object_ref(from->any.window);
	e->button.time = last_time + HOLD_MS;
	e->button.x = x;
	e->button.y = y;
	e->button.x_root = xr;
	e->button.y_root = yr;
	e->button.button = button;
	e->button.state = type == GDK_BUTTON_RELEASE ? GDK_BUTTON3_MASK : 0;
	gdk_event_set_device(e, gdk_event_get_device(from));
	gdk_event_set_source_device(e, gdk_event_get_source_device(from));
	gdk_event_set_screen(e, gdk_event_get_screen(from));
	gtk_main_do_event(e);
	gdk_event_free(e);
}

static gboolean hold(gpointer data)
{
	GdkEvent *e = g_queue_pop_head(&held);

	hold_timer = 0;
	drop_held();
	state = SWALLOW;	/* until the finger is up */
	if (!e)
		return G_SOURCE_REMOVE;
	if (debug)
		g_message("pad-longpress: long press");
	forget_finger();
	holding = e;	/* the menu may come later: kept until the next touch */
	click(e, GDK_BUTTON_PRESS, 3);
	click(e, GDK_BUTTON_RELEASE, 3);
	return G_SOURCE_REMOVE;
}

/* The scrolled window if the event is in an icon view or list. */
static GtkScrolledWindow *content_view(GdkEvent *e)
{
	GtkWidget *w = gtk_get_event_widget(e), *sw;
	const char *n;

	if (!w)
		return NULL;
	n = G_OBJECT_TYPE_NAME(w);
	if (debug)
		g_message("pad-longpress: %d on %s", e->type, n);
	if (!GTK_IS_TREE_VIEW(w) && !GTK_IS_ICON_VIEW(w) && !g_str_has_prefix(n, "NemoIcon") &&
	    !strstr(n, "Canvas"))
		return NULL;
	/* Column headers keep their own behaviour */
	if (GTK_IS_TREE_VIEW(w) &&
	    e->any.window != gtk_tree_view_get_bin_window(GTK_TREE_VIEW(w)))
		return NULL;
	sw = gtk_widget_get_ancestor(w, GTK_TYPE_SCROLLED_WINDOW);
	return sw ? GTK_SCROLLED_WINDOW(sw) : NULL;
}

static void handler(GdkEvent *e, gpointer data)
{
	GdkDevice *src = gdk_event_get_source_device(e);
	GtkScrolledWindow *sw;
	double x = 0, y = 0;
	guint32 t;

	if (!src || gdk_device_get_source(src) != GDK_SOURCE_TOUCHSCREEN) {
		if (e->type == GDK_BUTTON_PRESS || e->type == GDK_KEY_PRESS)
			forget_finger();
		gtk_main_do_event(e);
		return;
	}
	gdk_event_get_root_coords(e, &x, &y);
	t = gdk_event_get_time(e);

	switch ((int)e->type) {
	case GDK_TOUCH_BEGIN:
	case GDK_BUTTON_PRESS:
		forget_finger();
		if (fling_timer)
			g_source_remove(fling_timer);
		fling_timer = 0;
		if (state == PENDING) {		/* second finger */
			flush_held();
			state = IDLE;
		}
		/* Outside of the open menu: only close it */
		if (menu && gtk_widget_get_visible(GTK_WIDGET(menu))) {
			GtkWidget *w = gtk_get_event_widget(e);

			if (w && !GTK_IS_MENU_SHELL(w) &&
			    !gtk_widget_get_ancestor(w, GTK_TYPE_MENU_SHELL)) {
				gtk_menu_shell_cancel(GTK_MENU_SHELL(menu));
				drop_held();
				state = SWALLOW;
				return;
			}
		}
		sw = content_view(e);
		if (!sw)
			break;
		drop_held();
		set_view(sw);
		startx = lastx = x;
		starty = lasty = y;
		vx = vy = 0;
		last_time = t;
		starth = gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(sw));
		startv = gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(sw));
		g_queue_push_tail(&held, gdk_event_copy(e));
		hold_timer = g_timeout_add(HOLD_MS, hold, NULL);
		state = PENDING;
		return;
	case GDK_2BUTTON_PRESS:
	case GDK_3BUTTON_PRESS:
		if (state != PENDING)
			break;
		g_queue_push_tail(&held, gdk_event_copy(e));
		return;
	case GDK_TOUCH_UPDATE:
	case GDK_MOTION_NOTIFY:
		if (state == IDLE)
			break;
		if (state == PENDING && hypot(x - startx, y - starty) > SLOP) {
			drop_held();
			state = SCROLL;
			/* Without a jump by the slop */
			startx = lastx = x;
			starty = lasty = y;
			last_time = t;
		} else if (state == SCROLL) {
			double dt = MAX((gint32)(t - last_time), 1);

			vx = 0.6 * vx + 0.4 * (x - lastx) / dt;
			vy = 0.6 * vy + 0.4 * (y - lasty) / dt;
			lastx = x;
			lasty = y;
			last_time = t;
			scroll_to(starth - (x - startx), startv - (y - starty));
		}
		return;
	case GDK_TOUCH_END:
	case GDK_TOUCH_CANCEL:
	case GDK_BUTTON_RELEASE:
		if (state == IDLE)
			break;
		if (state == PENDING) {
			state = IDLE;
			if (e->type == GDK_TOUCH_CANCEL) {
				drop_held();
				return;
			}
			flush_held();
			break;
		}
		if (state == SCROLL && (gint32)(t - last_time) < 60 &&
		    e->type != GDK_TOUCH_CANCEL) {
			fling_time = g_get_monotonic_time();
			fling_timer = g_timeout_add(8, fling, NULL);
		}
		state = IDLE;
		return;
	default:
		break;
	}
	gtk_main_do_event(e);
}

/*
 * GTK 3 does not know where the finger is and would use the window's corner.
 * These replace GTK's functions for the program itself.
 */
#define REAL(name) __typeof__(&name) real = dlsym(RTLD_NEXT, #name)

static gboolean popup_at_finger(GtkMenu *m)
{
	REAL(gtk_menu_popup_at_rect);
	GdkRectangle r = { 0, 0, 1, 1 };
	double x, y;

	if (debug)
		g_message("pad-longpress: menu, finger %s", holding ? "known" : "unknown");
	if (!holding || !gdk_event_get_coords(holding, &x, &y))
		return FALSE;
	r.x = x;
	r.y = y;
	if (!real)
		return FALSE;
	set_menu(m);
	real(m, holding->any.window, &r, GDK_GRAVITY_SOUTH_EAST,
	     GDK_GRAVITY_NORTH_WEST, holding);
	return TRUE;
}

G_MODULE_EXPORT void gtk_menu_popup_at_rect(GtkMenu *m, GdkWindow *window,
					    const GdkRectangle *rect,
					    GdkGravity rect_anchor,
					    GdkGravity menu_anchor,
					    const GdkEvent *trigger)
{
	REAL(gtk_menu_popup_at_rect);

	if (!popup_at_finger(m) && real)
		real(m, window, rect, rect_anchor, menu_anchor, trigger);
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

G_MODULE_EXPORT void gtk_menu_popup_at_pointer(GtkMenu *m, const GdkEvent *trigger)
{
	REAL(gtk_menu_popup_at_pointer);

	if (!popup_at_finger(m) && real)
		real(m, trigger);
}

G_MODULE_EXPORT void gtk_menu_popup(GtkMenu *m, GtkWidget *shell, GtkWidget *item,
				    GtkMenuPositionFunc func, gpointer data,
				    guint button, guint32 time)
{
	REAL(gtk_menu_popup);

	if (!popup_at_finger(m) && real)
		real(m, shell, item, func, data, button, time);
}

G_MODULE_EXPORT void gtk_menu_popup_for_device(GtkMenu *m, GdkDevice *device,
					       GtkWidget *shell, GtkWidget *item,
					       GtkMenuPositionFunc func, gpointer data,
					       GDestroyNotify destroy, guint button,
					       guint32 time)
{
	REAL(gtk_menu_popup_for_device);

	if (!popup_at_finger(m) && real)
		real(m, device, shell, item, func, data, destroy, button, time);
}

#pragma GCC diagnostic pop

G_MODULE_EXPORT void gtk_module_init(gint *argc, gchar ***argv)
{
	unsetenv("LD_PRELOAD");
	unsetenv("GTK_MODULES");
	debug = g_getenv("PAD_LONGPRESS_DEBUG") != NULL;
	if (!g_getenv("PAD_LONGPRESS_OFF"))
		gdk_event_handler_set(handler, NULL, NULL);
}
