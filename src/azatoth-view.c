/* azatoth-view.c — Lightweight GTK+3 + WebKit2GTK-4.1 window viewer for Azatoth 0.1.5 mini */
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <webkit2/webkit2.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static gboolean g_no_close = FALSE;
static int g_dock_left = 0;
static int g_win_w = 900, g_win_h = 650, g_win_x = -1, g_win_y = -1;

static void on_web_view_close(WebKitWebView *view, GtkWidget *win) {
    (void)view;
    if (!g_no_close) gtk_widget_destroy(win);
}

static gboolean on_delete_event(GtkWidget *w, GdkEvent *e, gpointer data) {
    (void)w; (void)e; (void)data;
    return g_no_close ? TRUE : FALSE;
}

static void apply_strut(GtkWidget *widget, gpointer data) {
    (void)data;
    if (g_dock_left <= 0) return;
    GdkWindow *gdk_win = gtk_widget_get_window(widget);
    if (!gdk_win || !GDK_IS_X11_WINDOW(gdk_win)) return;
    Display *dpy = GDK_WINDOW_XDISPLAY(gdk_win);
    Window xwin = GDK_WINDOW_XID(gdk_win);
    int screen_h = gdk_screen_height();

    Atom strut_partial = XInternAtom(dpy, "_NET_WM_STRUT_PARTIAL", False);
    Atom strut = XInternAtom(dpy, "_NET_WM_STRUT", False);
    long sp[12] = { g_dock_left, 0, 0, 0, 0, screen_h, 0, 0, 0, 0, 0, 0 };
    long s[4] = { g_dock_left, 0, 0, 0 };
    XChangeProperty(dpy, xwin, strut_partial, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)sp, 12);
    XChangeProperty(dpy, xwin, strut, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)s, 4);
    XFlush(dpy);
}

static gboolean on_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w; (void)data;
    if (g_no_close) {
        if ((ev->state & GDK_MOD1_MASK) && ev->keyval == GDK_KEY_F4) return TRUE;
        if ((ev->state & GDK_CONTROL_MASK) && (ev->keyval == GDK_KEY_q || ev->keyval == GDK_KEY_w)) return TRUE;
    }
    return FALSE;
}

static void parse_geometry(const char *geom) {
    int w = 0, h = 0, x = -1, y = -1;
    if (sscanf(geom, "%dx%d+%d+%d", &w, &h, &x, &y) >= 2) {
        if (w > 0) g_win_w = w;
        if (h > 0) g_win_h = h;
        g_win_x = x;
        g_win_y = y;
    }
}

int main(int argc, char **argv) {
    const char *wm_class = "AzatothApp";
    const char *title = "Azatoth 0.1.5 mini";
    const char *url = "http://127.0.0.1:8765/";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--class") == 0 && i + 1 < argc) {
            wm_class = argv[++i];
        } else if (strcmp(argv[i], "--title") == 0 && i + 1 < argc) {
            title = argv[++i];
        } else if (strcmp(argv[i], "--geometry") == 0 && i + 1 < argc) {
            parse_geometry(argv[++i]);
        } else if (strcmp(argv[i], "--no-close") == 0) {
            g_no_close = TRUE;
        } else if (strcmp(argv[i], "--dock-left") == 0 && i + 1 < argc) {
            g_dock_left = atoi(argv[++i]);
        } else if (argv[i][0] != '-') {
            url = argv[i];
        }
    }

    gdk_set_program_class(wm_class);
    gtk_init(&argc, &argv);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), title);
    gtk_window_set_default_size(GTK_WINDOW(win), g_win_w, g_win_h);
    if (g_no_close) {
        gtk_window_set_deletable(GTK_WINDOW(win), FALSE);
        gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
        gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
        gtk_widget_set_size_request(win, g_win_w, g_win_h);
    }
    if (g_win_x >= 0 && g_win_y >= 0) {
        gtk_window_move(GTK_WINDOW(win), g_win_x, g_win_y);
    }

    WebKitSettings *settings = webkit_settings_new();
    webkit_settings_set_enable_javascript(settings, TRUE);
    webkit_settings_set_enable_html5_local_storage(settings, TRUE);
    webkit_settings_set_enable_write_console_messages_to_stdout(settings, FALSE);
    webkit_settings_set_javascript_can_access_clipboard(settings, TRUE);
    webkit_settings_set_hardware_acceleration_policy(settings, WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);

    WebKitWebView *view = WEBKIT_WEB_VIEW(webkit_web_view_new_with_settings(settings));
    gtk_container_add(GTK_CONTAINER(win), GTK_WIDGET(view));

    g_signal_connect(win, "delete-event", G_CALLBACK(on_delete_event), NULL);
    g_signal_connect(view, "close", G_CALLBACK(on_web_view_close), win);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_key_press), NULL);
    g_signal_connect(win, "realize", G_CALLBACK(apply_strut), NULL);
    g_signal_connect(win, "map-event", G_CALLBACK(apply_strut), NULL);

    webkit_web_view_load_uri(view, url);
    gtk_widget_show_all(win);
    if (g_win_x >= 0 && g_win_y >= 0) {
        gtk_window_move(GTK_WINDOW(win), g_win_x, g_win_y);
    }
    gtk_main();
    return 0;
}
