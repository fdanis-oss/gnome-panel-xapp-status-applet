// SPDX-FileCopyrightText: Copyright © 2026 Frédéric Danis
// SPDX-License-Identifier: GPL-3.0-or-later

#include "config.h"

#include <glib/gi18n-lib.h>

#include <gdk/gdk.h>
#include <gtk/gtk.h>

#include <libgnome-panel/gp-applet.h>
#include <libgnome-panel/gp-applet-info.h>
#include <libgnome-panel/gp-module.h>

#include "libxapp/xapp-status-icon-monitor.h"
#include "libxapp/xapp-status-icon.h"

#define XAPP_STATUS_APPLET_ID "xapp-status"
#define XAPP_STATUS_MODULE_ID "org.gnome.gnome-panel.xapp-status"
#define XAPP_STATUS_ICON_NAME "gnome-panel-notification-area"
#define XAPP_STATUS_FALLBACK_ICON "image-missing"

#define ICON_MARGIN 2
#define LABEL_MARGIN 5

typedef struct _GnomeXAppStatusApplet GnomeXAppStatusApplet;
typedef struct _GnomeXAppStatusAppletClass GnomeXAppStatusAppletClass;
typedef struct _XAppStatusWidget XAppStatusWidget;
typedef struct _XAppStatusWidgetClass XAppStatusWidgetClass;

GType status_widget_get_type (void);
GType gnome_xapp_status_applet_get_type (void);

#define XAPP_TYPE_STATUS_WIDGET (status_widget_get_type())
#define XAPP_STATUS_WIDGET(obj) ((XAppStatusWidget *)(obj))

#define GNOME_TYPE_XAPP_STATUS_APPLET (gnome_xapp_status_applet_get_type())
#define GNOME_XAPP_STATUS_APPLET(obj) ((GnomeXAppStatusApplet *)(obj))

struct _XAppStatusWidget
{
	GtkToggleButton parent;

	GpApplet   *applet;
	GObject    *proxy;
	GtkWidget  *box;
	GtkWidget  *image;
	GtkWidget  *label;

	GtkOrientation  orientation;
	GtkPositionType position;
	guint           icon_size;

	gboolean highlight_both_menus;
	gboolean menu_opened;
};

struct _XAppStatusWidgetClass
{
	GtkToggleButtonClass parent_class;
};

struct _GnomeXAppStatusApplet
{
	GpApplet parent;

	GtkWidget              *box;
	XAppStatusIconMonitor  *monitor;
	GHashTable             *widgets;
};

struct _GnomeXAppStatusAppletClass
{
	GpAppletClass parent_class;
};

G_DEFINE_TYPE (XAppStatusWidget, status_widget, GTK_TYPE_TOGGLE_BUTTON)
G_DEFINE_TYPE (GnomeXAppStatusApplet, gnome_xapp_status_applet, GP_TYPE_APPLET)

static gchar *status_widget_get_proxy_string(XAppStatusWidget *self,
                                             const gchar *property)
{
	gchar *value;

	value = NULL;
	g_object_get(self->proxy, property, &value, NULL);

	return value;
}

static gboolean status_widget_get_proxy_boolean(XAppStatusWidget *self,
                                                const gchar *property)
{
	gboolean value;

	value = FALSE;
	g_object_get(self->proxy, property, &value, NULL);

	return value;
}

static void status_widget_set_proxy_icon_size(XAppStatusWidget *self,
                                              guint icon_size)
{
	g_object_set(self->proxy, "icon-size", (gint) icon_size, NULL);
}

static gboolean status_widget_is_file_icon(const gchar *icon_name)
{
	if (icon_name == NULL || *icon_name == '\0')
		return FALSE;

	return g_path_is_absolute(icon_name) ||
			g_file_test(icon_name, G_FILE_TEST_EXISTS);
}

static gchar *status_widget_resolve_icon_name(XAppStatusWidget *self,
                                              const gchar *icon_name)
{
	GtkIconTheme *theme;
	gchar *candidate;

	if (icon_name == NULL || *icon_name == '\0')
		return NULL;

	if (status_widget_is_file_icon(icon_name))
		return g_strdup(icon_name);

	if (!gp_applet_get_prefer_symbolic_icons(self->applet))
		return g_strdup(icon_name);

	if (g_str_has_suffix(icon_name, "-symbolic"))
		return g_strdup(icon_name);

	theme = gtk_icon_theme_get_default();
	candidate = g_strconcat(icon_name, "-symbolic", NULL);

	if (gtk_icon_theme_has_icon(theme, candidate))
		return candidate;

	g_free(candidate);

	return g_strdup(icon_name);
}

static guint status_widget_get_target_icon_size(XAppStatusWidget *self)
{
	guint panel_icon_size;

	panel_icon_size = gp_applet_get_panel_icon_size(self->applet);

	if (panel_icon_size < 16)
		panel_icon_size = 16;

	if (panel_icon_size > ICON_MARGIN * 2)
		panel_icon_size -= ICON_MARGIN * 2;

	return panel_icon_size;
}

static void status_widget_update_label_visibility(XAppStatusWidget *self)
{
	const gchar *label;

	label = gtk_label_get_text(GTK_LABEL(self->label));

	if (self->orientation == GTK_ORIENTATION_HORIZONTAL &&
		label != NULL && *label != '\0') {
		gtk_widget_set_visible(self->label, TRUE);
		gtk_widget_set_margin_start(self->label, LABEL_MARGIN);
	} else {
		gtk_widget_set_visible(self->label, FALSE);
		gtk_widget_set_margin_start(self->label, 0);
	}
}

static void status_widget_update_orientation(XAppStatusWidget *self)
{
	gtk_orientable_set_orientation(GTK_ORIENTABLE(self->box), self->orientation);

	if (self->orientation == GTK_ORIENTATION_HORIZONTAL) {
		gtk_widget_set_margin_start(GTK_WIDGET(self), ICON_MARGIN);
		gtk_widget_set_margin_end(GTK_WIDGET(self), ICON_MARGIN);
		gtk_widget_set_margin_top(GTK_WIDGET(self), 0);
		gtk_widget_set_margin_bottom(GTK_WIDGET(self), 0);
	} else {
		gtk_widget_set_margin_start(GTK_WIDGET(self), 0);
		gtk_widget_set_margin_end(GTK_WIDGET(self), 0);
		gtk_widget_set_margin_top(GTK_WIDGET(self), ICON_MARGIN);
		gtk_widget_set_margin_bottom(GTK_WIDGET(self), ICON_MARGIN);
	}

	status_widget_update_label_visibility(self);
}

static void status_widget_update_tooltip(XAppStatusWidget *self)
{
	gchar *tooltip_text;

	tooltip_text = status_widget_get_proxy_string(self, "tooltip-text");

	if (tooltip_text != NULL && *tooltip_text != '\0')
		gtk_widget_set_tooltip_markup(GTK_WIDGET(self), tooltip_text);
	else
		gtk_widget_set_tooltip_text(GTK_WIDGET(self), NULL);

	g_free(tooltip_text);
}

static void status_widget_update_visibility(XAppStatusWidget *self)
{
	gtk_widget_set_visible(GTK_WIDGET(self),
	                       status_widget_get_proxy_boolean(self, "visible"));
}

static void status_widget_update_metadata(XAppStatusWidget *self)
{
	gchar *metadata;

	metadata = status_widget_get_proxy_string(self, "metadata");
	self->highlight_both_menus = metadata != NULL &&
			g_strrstr(metadata, "\"highlight-both-menus\"") != NULL &&
			g_strrstr(metadata, "true") != NULL;
	g_free(metadata);
}

static void status_widget_update_label(XAppStatusWidget *self)
{
	gchar *label;

	label = status_widget_get_proxy_string(self, "label");
	gtk_label_set_text(GTK_LABEL(self->label), label != NULL ? label : "");
	status_widget_update_label_visibility(self);
	g_free(label);
}

static void status_widget_update_icon(XAppStatusWidget *self)
{
	gchar *icon_name;
	gchar *resolved_name;
	guint icon_size;
	GIcon *icon;

	icon_name = status_widget_get_proxy_string(self, "icon-name");
	resolved_name = status_widget_resolve_icon_name(self, icon_name);
	icon_size = status_widget_get_target_icon_size(self);

	self->icon_size = icon_size;
	status_widget_set_proxy_icon_size(self, icon_size);
	gtk_image_set_pixel_size(GTK_IMAGE(self->image), icon_size);

	icon = NULL;

	if (resolved_name != NULL && *resolved_name != '\0') {
		if (status_widget_is_file_icon(resolved_name)) {
			GFile *file;

			file = g_file_new_for_path(resolved_name);
			icon = g_file_icon_new(file);
			g_object_unref(file);
		} else {
			icon = g_themed_icon_new(resolved_name);
		}
	}

	if (icon != NULL) {
		gtk_image_set_from_gicon(GTK_IMAGE(self->image), icon,
		                         GTK_ICON_SIZE_MENU);
		g_object_unref(icon);
	} else {
		gtk_image_set_from_icon_name(GTK_IMAGE(self->image),
		                             XAPP_STATUS_FALLBACK_ICON,
		                             GTK_ICON_SIZE_MENU);
	}

	g_free(resolved_name);
	g_free(icon_name);
}

static void status_widget_menu_state_changed(XAppStatusWidget *self,
                                             const gchar *property_name)
{
	gboolean open;

	open = status_widget_get_proxy_boolean(self, property_name);

	if (!self->menu_opened || !open) {
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self), FALSE);
		return;
	}

	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self), TRUE);
	self->menu_opened = FALSE;
}

static void status_widget_call_proxy_method(XAppStatusWidget *self,
                                            const gchar *method,
											GVariant *parameters)
{
	g_dbus_proxy_call(G_DBUS_PROXY(self->proxy), method, parameters,
	                  G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

static void status_widget_get_popup_origin(XAppStatusWidget *self,
                                           gint *x, gint *y)
{
	GtkAllocation allocation;
	GdkWindow *window;
	gint window_x;
	gint window_y;

	window = gtk_widget_get_window(GTK_WIDGET(self));
	gtk_widget_get_allocation(GTK_WIDGET(self), &allocation);

	window_x = 0;
	window_y = 0;

	if (window != NULL)
		gdk_window_get_origin(window, &window_x, &window_y);

	switch (self->position) {
		case GTK_POS_TOP:
			*x = window_x + allocation.x;
			*y = window_y + allocation.y + allocation.height;
			break;

		case GTK_POS_BOTTOM:
			*x = window_x + allocation.x;
			*y = window_y + allocation.y;
			break;

		case GTK_POS_LEFT:
			*x = window_x + allocation.x + allocation.width;
			*y = window_y + allocation.y;
			break;

		case GTK_POS_RIGHT:
		default:
			*x = window_x + allocation.x;
			*y = window_y + allocation.y;
			break;
	}
}

static gboolean gnome_xapp_status_applet_sort_icons(GnomeXAppStatusApplet *self);

static void status_widget_proxy_notify(GObject *proxy, GParamSpec *pspec,
                                       gpointer user_data)
{
	XAppStatusWidget *self;

	(void) proxy;

	self = XAPP_STATUS_WIDGET(user_data);

	if (g_strcmp0(pspec->name, "icon-name") == 0)
		status_widget_update_icon(self);
	else if (g_strcmp0(pspec->name, "label") == 0)
		status_widget_update_label(self);
	else if (g_strcmp0(pspec->name, "tooltip-text") == 0)
		status_widget_update_tooltip(self);
	else if (g_strcmp0(pspec->name, "visible") == 0)
		status_widget_update_visibility(self);
	else if (g_strcmp0(pspec->name, "metadata") == 0)
		status_widget_update_metadata(self);
	else if (g_strcmp0(pspec->name, "primary-menu-is-open") == 0)
		status_widget_menu_state_changed(self, "primary-menu-is-open");
	else if (g_strcmp0(pspec->name, "secondary-menu-is-open") == 0)
		status_widget_menu_state_changed(self, "secondary-menu-is-open");
}

static gboolean status_widget_button_press(GtkWidget *widget,
                                           GdkEventButton *event)
{
	XAppStatusWidget *self;
	gint x;
	gint y;

	self = XAPP_STATUS_WIDGET(widget);
	self->menu_opened = FALSE;

	if ((event->state & GDK_CONTROL_MASK) != 0 &&
			event->button == GDK_BUTTON_SECONDARY)
		return GDK_EVENT_PROPAGATE;

	status_widget_get_popup_origin(self, &x, &y);

	status_widget_call_proxy_method(self, "ButtonPress",
	                                g_variant_new ("(iiuui)", x, y,
	                                event->button, event->time,
	                                self->position));

	if (event->button == GDK_BUTTON_MIDDLE ||
			event->button == GDK_BUTTON_SECONDARY)
		return GDK_EVENT_STOP;

	return GDK_EVENT_STOP;
}

static gboolean status_widget_button_release(GtkWidget *widget,
                                             GdkEventButton *event)
{
	XAppStatusWidget *self;
	gint x;
	gint y;

	self = XAPP_STATUS_WIDGET(widget);

	if (event->button == GDK_BUTTON_PRIMARY)
		self->menu_opened = TRUE;
	else if (event->button == GDK_BUTTON_SECONDARY &&
			self->highlight_both_menus)
		self->menu_opened = TRUE;

	status_widget_get_popup_origin(self, &x, &y);

	status_widget_call_proxy_method(self, "ButtonRelease",
	                                g_variant_new ("(iiuui)", x, y,
	                                event->button, event->time,
	                                self->position));

	return GDK_EVENT_PROPAGATE;
}

static gboolean status_widget_scroll(GtkWidget *widget,
                                     GdkEventScroll *event)
{
	XAppStatusWidget *self;
	XAppScrollDirection direction;
	gint delta;
	gdouble dx;
	gdouble dy;

	self = XAPP_STATUS_WIDGET(widget);
	direction = XAPP_SCROLL_UP;
	delta = 0;

	switch (event->direction) {
			case GDK_SCROLL_UP:
				direction = XAPP_SCROLL_UP;
				delta = -1;
				break;

			case GDK_SCROLL_DOWN:
				direction = XAPP_SCROLL_DOWN;
				delta = 1;
				break;

			case GDK_SCROLL_LEFT:
				direction = XAPP_SCROLL_LEFT;
				delta = -1;
				break;

			case GDK_SCROLL_RIGHT:
				direction = XAPP_SCROLL_RIGHT;
				delta = 1;
				break;

			case GDK_SCROLL_SMOOTH:
			default:
				dx = 0.0;
				dy = 0.0;
				gdk_event_get_scroll_deltas((GdkEvent *) event, &dx, &dy);

				if (ABS (dy) >= ABS (dx)) {
					direction = dy <= 0.0 ? XAPP_SCROLL_UP : XAPP_SCROLL_DOWN;
					delta = (gint) dy;
				}
				else {
					direction = dx <= 0.0 ? XAPP_SCROLL_LEFT : XAPP_SCROLL_RIGHT;
					delta = (gint) dx;
				}
				break;
		}

	status_widget_call_proxy_method(self, "Scroll", g_variant_new ("(iiu)",
	                                delta, direction, event->time));

	return GDK_EVENT_STOP;
}

static void status_widget_dispose(GObject *object)
{
	XAppStatusWidget *self;

	self = XAPP_STATUS_WIDGET(object);

	if (self->proxy != NULL)
		g_signal_handlers_disconnect_by_data(self->proxy, self);

	g_clear_object(&self->proxy);

	G_OBJECT_CLASS(status_widget_parent_class)->dispose(object);
}

static void status_widget_class_init(XAppStatusWidgetClass *klass)
{
	GObjectClass *object_class;
	GtkWidgetClass *widget_class;

	object_class = G_OBJECT_CLASS(klass);
	widget_class = GTK_WIDGET_CLASS(klass);

	object_class->dispose = status_widget_dispose;

	widget_class->button_press_event = status_widget_button_press;
	widget_class->button_release_event = status_widget_button_release;
	widget_class->scroll_event = status_widget_scroll;
}

static void status_widget_init(XAppStatusWidget *self)
{
	self->orientation = GTK_ORIENTATION_HORIZONTAL;
	self->position = GTK_POS_TOP;

	gtk_widget_add_events(GTK_WIDGET(self), GDK_SCROLL_MASK);
	gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(self), FALSE);
	gtk_button_set_relief(GTK_BUTTON(self), GTK_RELIEF_NONE);
	gtk_widget_set_can_focus(GTK_WIDGET(self), FALSE);
	gtk_widget_set_can_default(GTK_WIDGET(self), FALSE);
	gtk_button_set_focus_on_click(GTK_BUTTON(self), FALSE);

	self->box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	self->image = gtk_image_new();
	self->label = gtk_label_new(NULL);

	gtk_box_pack_start(GTK_BOX(self->box), self->image, TRUE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(self->box), self->label, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(self), self->box);

	gtk_widget_show(self->image);
	gtk_widget_show(self->box);
}

static XAppStatusWidget *status_widget_new(GpApplet   *applet,
                                           GDBusProxy *proxy)
{
	XAppStatusWidget *self;

	self = g_object_new(status_widget_get_type(), NULL);
	self->applet = applet;
	self->proxy = G_OBJECT(g_object_ref(proxy));
	self->orientation = gp_applet_get_orientation(applet);
	self->position = gp_applet_get_position(applet);

	g_signal_connect(proxy, "notify", G_CALLBACK(status_widget_proxy_notify),
	                 self);

	status_widget_update_metadata(self);
	status_widget_update_label(self);
	status_widget_update_tooltip(self);
	status_widget_update_visibility(self);
	status_widget_update_orientation(self);
	status_widget_update_icon(self);

	return self;
}

static gchar *gnome_xapp_status_applet_make_key (GDBusProxy *proxy)
{
	return g_strdup_printf("%s%s", g_dbus_proxy_get_name (proxy),
	                       g_dbus_proxy_get_object_path (proxy));
}

static void gnome_xapp_status_applet_update_widget(gpointer key,
                                                   gpointer value,
                                                   gpointer user_data)
{
	XAppStatusWidget *widget;
	GnomeXAppStatusApplet *self;

	(void) key;

	widget = XAPP_STATUS_WIDGET(value);
	self = GNOME_XAPP_STATUS_APPLET(user_data);

	widget->orientation = gp_applet_get_orientation(GP_APPLET(self));
	widget->position = gp_applet_get_position(GP_APPLET(self));

	status_widget_update_orientation(widget);
	status_widget_update_icon(widget);
}

static gint gnome_xapp_status_applet_compare_icons(gconstpointer a,
                                                   gconstpointer b)
{
	XAppStatusWidget *widget_a;
	XAppStatusWidget *widget_b;
	gchar *name_a;
	gchar *name_b;
	gchar *icon_a;
	gchar *icon_b;
	gboolean symbolic_a;
	gboolean symbolic_b;
	gint result;

	widget_a = XAPP_STATUS_WIDGET((gpointer) a);
	widget_b = XAPP_STATUS_WIDGET((gpointer) b);

	icon_a = status_widget_get_proxy_string(widget_a, "icon-name");
	icon_b = status_widget_get_proxy_string(widget_b, "icon-name");
	symbolic_a = icon_a != NULL && g_str_has_suffix(icon_a, "symbolic");
	symbolic_b = icon_b != NULL && g_str_has_suffix(icon_b, "symbolic");

	if (symbolic_a != symbolic_b) {
		result = symbolic_a ? -1 : 1;
		g_free(icon_a);
		g_free(icon_b);
		return result;
	}

	name_a = status_widget_get_proxy_string(widget_a, "name");
	name_b = status_widget_get_proxy_string(widget_b, "name");

	if (g_str_has_prefix(name_a != NULL ? name_a : "", "org.x.StatusIcon."))
		memmove(name_a, name_a + strlen("org.x.StatusIcon."),
		        strlen(name_a + strlen("org.x.StatusIcon.")) + 1);

	if (g_str_has_prefix(name_b != NULL ? name_b : "", "org.x.StatusIcon."))
		memmove(name_b, name_b + strlen("org.x.StatusIcon."),
		        strlen(name_b + strlen("org.x.StatusIcon.")) + 1);

	result = g_ascii_strcasecmp(name_a != NULL ? name_a : "",
	                            name_b != NULL ? name_b : "");

	g_free(icon_a);
	g_free(icon_b);
	g_free(name_a);
	g_free(name_b);

	return result;
}

static gboolean gnome_xapp_status_applet_sort_icons(GnomeXAppStatusApplet *self)
{
	GList *values;
	GList *iter;
	gint position;

	values = g_hash_table_get_values(self->widgets);
	values = g_list_sort(values, gnome_xapp_status_applet_compare_icons);

	position = 0;

	for (iter = values; iter != NULL; iter = iter->next) {
		gtk_box_reorder_child(GTK_BOX(self->box), GTK_WIDGET(iter->data),
		                      position);
		position++;
	}

	g_list_free(values);

	return G_SOURCE_REMOVE;
}

static void gnome_xapp_status_applet_schedule_sort(GnomeXAppStatusApplet *self)
{
	g_idle_add((GSourceFunc) gnome_xapp_status_applet_sort_icons, self);
}

static void gnome_xapp_status_applet_proxy_name_changed (GObject *proxy,
                                                         GParamSpec *pspec,
                                                         gpointer user_data)
{
	(void) proxy;
	(void) pspec;

	gnome_xapp_status_applet_schedule_sort(GNOME_XAPP_STATUS_APPLET(user_data));
}

static void
gnome_xapp_status_applet_icon_added (XAppStatusIconMonitor *monitor,
                                     GObject *proxy, gpointer user_data)
{
	GnomeXAppStatusApplet *self;
	gchar *key;
	XAppStatusWidget *widget;

	(void) monitor;

	self = GNOME_XAPP_STATUS_APPLET(user_data);
	key = gnome_xapp_status_applet_make_key(G_DBUS_PROXY(proxy));

	if (g_hash_table_contains(self->widgets, key)) {
		g_free(key);
		return;
	}

	widget = status_widget_new(GP_APPLET(self), G_DBUS_PROXY(proxy));
	gtk_box_pack_start(GTK_BOX(self->box), GTK_WIDGET(widget), FALSE, FALSE, 0);
	gtk_widget_show(GTK_WIDGET(widget));
	status_widget_update_visibility(widget);

	g_signal_connect(proxy, "notify::name",
	                 G_CALLBACK(gnome_xapp_status_applet_proxy_name_changed),
	                 self);

	g_hash_table_insert(self->widgets, key, widget);
	gnome_xapp_status_applet_schedule_sort(self);
}

static void gnome_xapp_status_applet_icon_removed(XAppStatusIconMonitor *monitor,
                                                  GObject *proxy,
                                                  gpointer user_data)
{
	GnomeXAppStatusApplet *self;
	gchar *key;
	GtkWidget *widget;

	(void) monitor;

	self = GNOME_XAPP_STATUS_APPLET(user_data);
	key = gnome_xapp_status_applet_make_key(G_DBUS_PROXY(proxy));
	widget = g_hash_table_lookup(self->widgets, key);

	if (widget != NULL)
		gtk_container_remove(GTK_CONTAINER(self->box), widget);

	g_signal_handlers_disconnect_by_data(proxy, self);
	g_hash_table_remove(self->widgets, key);
	g_free(key);

	gnome_xapp_status_applet_schedule_sort(self);
}

static void gnome_xapp_status_applet_update_icons_cb(GpApplet *applet,
                                                     GParamSpec *pspec,
                                                     gpointer user_data)
{
	(void) applet;
	(void) pspec;

	g_hash_table_foreach(GNOME_XAPP_STATUS_APPLET(user_data)->widgets,
	                     gnome_xapp_status_applet_update_widget, user_data);
}

static void gnome_xapp_status_applet_placement_changed(GpApplet *applet,
                                                       GtkOrientation orientation,
                                                       GtkPositionType position)
{
	GnomeXAppStatusApplet *self;

	(void) position;

	self = GNOME_XAPP_STATUS_APPLET(applet);

	gtk_orientable_set_orientation(GTK_ORIENTABLE(self->box), orientation);

	if (orientation == GTK_ORIENTATION_HORIZONTAL) {
		gtk_widget_set_margin_start(self->box, ICON_MARGIN);
		gtk_widget_set_margin_end(self->box, ICON_MARGIN);
		gtk_widget_set_margin_top(self->box, 0);
		gtk_widget_set_margin_bottom(self->box, 0);
	} else {
		gtk_widget_set_margin_start(self->box, 0);
		gtk_widget_set_margin_end(self->box, 0);
		gtk_widget_set_margin_top(self->box, ICON_MARGIN);
		gtk_widget_set_margin_bottom(self->box, ICON_MARGIN);
	}

	g_hash_table_foreach(self->widgets, gnome_xapp_status_applet_update_widget,
	                     self);
}

static void gnome_xapp_status_applet_constructed(GObject *object)
{
	GnomeXAppStatusApplet *self;

	G_OBJECT_CLASS(gnome_xapp_status_applet_parent_class)->constructed(object);

	self = GNOME_XAPP_STATUS_APPLET(object);
	self->monitor = xapp_status_icon_monitor_new();

	g_signal_connect(self->monitor, "icon-added",
	                 G_CALLBACK(gnome_xapp_status_applet_icon_added), self);
	g_signal_connect(self->monitor, "icon-removed",
	                 G_CALLBACK(gnome_xapp_status_applet_icon_removed), self);
}

static void gnome_xapp_status_applet_dispose(GObject *object)
{
	GnomeXAppStatusApplet *self;

	self = GNOME_XAPP_STATUS_APPLET(object);

	g_clear_object(&self->monitor);

	if (self->widgets != NULL) {
		g_hash_table_unref(self->widgets);
		self->widgets = NULL;
	}

	G_OBJECT_CLASS(gnome_xapp_status_applet_parent_class)->dispose(object);
}

static void gnome_xapp_status_applet_class_init(GnomeXAppStatusAppletClass *klass)
{
	GObjectClass *object_class;
	GpAppletClass *applet_class;

	object_class = G_OBJECT_CLASS(klass);
	applet_class = GP_APPLET_CLASS(klass);

	object_class->constructed = gnome_xapp_status_applet_constructed;
	object_class->dispose = gnome_xapp_status_applet_dispose;

	applet_class->placement_changed = gnome_xapp_status_applet_placement_changed;
}

static void gnome_xapp_status_applet_init(GnomeXAppStatusApplet *self)
{
	GtkOrientation orientation;

	gp_applet_set_flags(GP_APPLET(self),
	                    GP_APPLET_FLAGS_EXPAND_MINOR | GP_APPLET_FLAGS_HAS_HANDLE);
	gtk_widget_set_can_focus(GTK_WIDGET(self), FALSE);

	self->widgets = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
	                                      g_object_unref);

	orientation = gp_applet_get_orientation(GP_APPLET(self));

	self->box = gtk_box_new(orientation, 0);
	gtk_container_add(GTK_CONTAINER(self), self->box);
	gtk_widget_show(self->box);

	g_signal_connect(self, "notify::panel-icon-size",
	                 G_CALLBACK(gnome_xapp_status_applet_update_icons_cb),
	                 self);
	g_signal_connect(self, "notify::prefer-symbolic-icons",
	                 G_CALLBACK(gnome_xapp_status_applet_update_icons_cb),
	                 self);
}

static GpAppletInfo *gnome_xapp_status_get_applet_info(const gchar *id)
{
	GpAppletInfo *info;

	if (g_strcmp0(id, XAPP_STATUS_APPLET_ID) != 0)
		return NULL;

	info = gp_applet_info_new(gnome_xapp_status_applet_get_type,
	                          _("XApp Status Icons"),
	                          _("Display XApp notification icons with panel-aware sizing and theme support"),
	                          XAPP_STATUS_ICON_NAME);

	gp_applet_info_set_backends(info, "x11");

	return info;
}

static const gchar *gnome_xapp_status_get_applet_id_from_iid(const gchar *iid)
{
	if (g_strcmp0(iid, "xapp-status::xapp-status") == 0)
		return XAPP_STATUS_APPLET_ID;

	return NULL;
}

void gp_module_load(GpModule *module)
{
	bindtextdomain(GETTEXT_PACKAGE, LOCALEDIR);
	bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
	gp_module_set_gettext_domain(module, GETTEXT_PACKAGE);

	gp_module_set_abi_version(module, GP_MODULE_ABI_VERSION);
	gp_module_set_id(module, XAPP_STATUS_MODULE_ID);
	gp_module_set_version(module, PACKAGE_VERSION);

	gp_module_set_applet_ids(module, XAPP_STATUS_APPLET_ID, NULL);
	gp_module_set_get_applet_info(module, gnome_xapp_status_get_applet_info);
	gp_module_set_compatibility(module, gnome_xapp_status_get_applet_id_from_iid);
}
