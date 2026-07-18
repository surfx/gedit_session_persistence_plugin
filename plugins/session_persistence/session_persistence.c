#include <gedit/gedit-window-activatable.h>
#include <gedit/gedit-window.h>
#include <gedit/gedit-document.h>
#include <gedit/gedit-commands.h>
#include <gedit/gedit-tab.h>
#include <gtksourceview/gtksource.h>
#include <libpeas/peas-object-module.h>
#include <gtk/gtk.h>
#include <gio/gio.h>
#include <string.h>

#define SESSION_TYPE_C_PLUGIN (session_c_plugin_get_type ())
G_DECLARE_FINAL_TYPE (SessionCPlugin, session_c_plugin, SESSION, C_PLUGIN, GObject)

struct _SessionCPlugin {
	GObject parent_instance;
	GeditWindow *window;
    gboolean is_restoring;
};

static void session_c_plugin_window_activatable_iface_init (GeditWindowActivatableInterface *iface);
G_DEFINE_DYNAMIC_TYPE_EXTENDED (SessionCPlugin, session_c_plugin, G_TYPE_OBJECT, 0,
                                G_IMPLEMENT_INTERFACE_DYNAMIC (GEDIT_TYPE_WINDOW_ACTIVATABLE, session_c_plugin_window_activatable_iface_init))

static char *get_session_file () {
    return g_build_filename (g_get_user_config_dir (), "gedit", "session_manifest.ini", NULL);
}

static char *get_cache_dir () {
    char *dir = g_build_filename (g_get_user_cache_dir (), "gedit", "session_backups", NULL);
    g_mkdir_with_parents (dir, 0755);
    return dir;
}

static void save_session (SessionCPlugin *plugin) {
    GKeyFile *keyfile = g_key_file_new ();
    GList *docs = gedit_window_get_documents (plugin->window);
    char *cache_dir = get_cache_dir ();
    int i = 0;

    // Salvar estado da janela
    gint width, height, x, y;
    gtk_window_get_size (GTK_WINDOW (plugin->window), &width, &height);
    gtk_window_get_position (GTK_WINDOW (plugin->window), &x, &y);
    gboolean is_maximized = gtk_window_is_maximized (GTK_WINDOW (plugin->window));
    
    g_key_file_set_integer (keyfile, "Window", "width", width);
    g_key_file_set_integer (keyfile, "Window", "height", height);
    g_key_file_set_integer (keyfile, "Window", "x", x);
    g_key_file_set_integer (keyfile, "Window", "y", y);
    g_key_file_set_boolean (keyfile, "Window", "maximized", is_maximized);

    for (GList *l = docs; l != NULL; l = l->next) {
        GeditDocument *doc = GEDIT_DOCUMENT (l->data);
        GtkSourceFile *file = gedit_document_get_file (doc);
        GFile *location = gtk_source_file_get_location (file);
        gboolean modified = gtk_text_buffer_get_modified (GTK_TEXT_BUFFER (doc));
        char group[32];
        snprintf (group, sizeof(group), "Tab%d", i++);

        if (location) {
            char *uri = g_file_get_uri (location);
            g_key_file_set_string (keyfile, group, "uri", uri);
            g_free (uri);

            GFileInfo *info = g_file_query_info (location, "time::modified", 0, NULL, NULL);
            if (info) {
                g_key_file_set_uint64 (keyfile, group, "mtime", g_file_info_get_attribute_uint64 (info, "time::modified"));
                g_object_unref (info);
            }
        } else {
            char *name = gedit_document_get_short_name_for_display (doc);
            g_key_file_set_string (keyfile, group, "name", name);
            g_free (name);
        }

        if (modified) {
            GtkTextIter start, end;
            gtk_text_buffer_get_bounds (GTK_TEXT_BUFFER (doc), &start, &end);
            char *text = gtk_text_buffer_get_text (GTK_TEXT_BUFFER (doc), &start, &end, TRUE);
            char *bname = g_strdup_printf ("backup_%d.txt", i);
            char *bpath = g_build_filename (cache_dir, bname, NULL);
            
            g_file_set_contents (bpath, text, -1, NULL);
            g_key_file_set_string (keyfile, group, "backup", bpath);
            
            g_free (text); g_free (bname); g_free (bpath);
        }
    }

    char *data = g_key_file_to_data (keyfile, NULL, NULL);
    char *path = get_session_file ();
    g_file_set_contents (path, data, -1, NULL);
    
    g_free (data); g_free (path); g_free (cache_dir);
    g_key_file_free (keyfile); g_list_free (docs);
}

static gboolean cleanup_empty_tabs (gpointer user_data) {
    SessionCPlugin *plugin = SESSION_C_PLUGIN (user_data);
    GList *docs = gedit_window_get_documents (plugin->window);
    
    // Só limpamos se houver mais de um documento (o restaurado + o vazio)
    if (g_list_length(docs) > 1) {
        for (GList *l = docs; l != NULL; l = l->next) {
            GeditDocument *doc = GEDIT_DOCUMENT (l->data);
            GtkSourceFile *file = gedit_document_get_file (doc);
            
            if (gtk_source_file_get_location (file) == NULL &&
                !gtk_text_buffer_get_modified (GTK_TEXT_BUFFER (doc))) {
                GtkTextIter start, end;
                gtk_text_buffer_get_bounds (GTK_TEXT_BUFFER (doc), &start, &end);
                char *text = gtk_text_buffer_get_text (GTK_TEXT_BUFFER (doc), &start, &end, TRUE);
                
                if (strlen(text) == 0) {
                    GeditTab *tab = gedit_tab_get_from_document (doc);
                    gedit_window_close_tab (plugin->window, tab);
                }
                g_free(text);
            }
        }
    }
    g_list_free(docs);
    return FALSE; // Executa apenas uma vez
}

static void restore_session (SessionCPlugin *plugin) {
    char *path = get_session_file ();
    GKeyFile *keyfile = g_key_file_new ();
    if (!g_key_file_load_from_file (keyfile, path, G_KEY_FILE_NONE, NULL)) {
        g_key_file_free (keyfile); g_free (path); return;
    }

    plugin->is_restoring = TRUE;

    // Restaurar estado da janela
    if (g_key_file_has_group (keyfile, "Window")) {
        gint width = g_key_file_get_integer (keyfile, "Window", "width", NULL);
        gint height = g_key_file_get_integer (keyfile, "Window", "height", NULL);
        gint x = g_key_file_get_integer (keyfile, "Window", "x", NULL);
        gint y = g_key_file_get_integer (keyfile, "Window", "y", NULL);
        gboolean maximized = g_key_file_get_boolean (keyfile, "Window", "maximized", NULL);

        if (width > 0 && height > 0) {
            gtk_window_resize (GTK_WINDOW (plugin->window), width, height);
            gtk_window_move (GTK_WINDOW (plugin->window), x, y);
        }
        if (maximized) {
            gtk_window_maximize (GTK_WINDOW (plugin->window));
        }
    }

    char **groups = g_key_file_get_groups (keyfile, NULL);
    int restored = 0;

    for (int i = 0; groups[i] != NULL; i++) {
        char *uri = g_key_file_get_string (keyfile, groups[i], "uri", NULL);
        char *backup = g_key_file_get_string (keyfile, groups[i], "backup", NULL);
        guint64 saved_mtime = g_key_file_get_uint64 (keyfile, groups[i], "mtime", NULL);
        
        gboolean load_from_backup = FALSE;
        if (backup) {
            load_from_backup = TRUE;
            if (uri) {
                GFile *loc = g_file_new_for_uri (uri);
                GFileInfo *info = g_file_query_info (loc, "time::modified", 0, NULL, NULL);
                if (info) {
                    guint64 disk_mtime = g_file_info_get_attribute_uint64 (info, "time::modified");
                    // Se o arquivo no disco é mais novo que o momento que salvamos a sessão,
                    // priorizamos o disco (mudança externa)
                    if (disk_mtime > saved_mtime) {
                        load_from_backup = FALSE;
                    }
                    g_object_unref (info);
                }
                g_object_unref (loc);
            }
        }

        if (load_from_backup) {
            char *text;
            if (g_file_get_contents (backup, &text, NULL, NULL)) {
                GeditTab *tab = gedit_window_create_tab (plugin->window, TRUE);
                GeditDocument *doc = gedit_tab_get_document (tab);
                gtk_text_buffer_set_text (GTK_TEXT_BUFFER (doc), text, -1);
                
                if (uri) {
                    GFile *loc = g_file_new_for_uri (uri);
                    GtkSourceFile *file = gedit_document_get_file (doc);
                    gtk_source_file_set_location (file, loc);
                    g_object_unref (loc);
                    gtk_text_buffer_set_modified (GTK_TEXT_BUFFER (doc), TRUE);
                }
                g_free (text); restored++;
            }
        } else if (uri) {
            GFile *loc = g_file_new_for_uri (uri);
            gedit_commands_load_location (plugin->window, loc, NULL, 0, 0);
            g_object_unref (loc); restored++;
        }
        g_free (uri); g_free (backup);
    }

    if (restored > 0) {
        // Delay de 200ms para garantir que o gedit terminou de montar a UI
        g_timeout_add (200, cleanup_empty_tabs, plugin);
    }

    g_strfreev (groups);
    g_key_file_free (keyfile); g_free (path);
    plugin->is_restoring = FALSE;
}

static gboolean on_delete_event (GtkWidget *window, GdkEvent *event, gpointer user_data) {
    SessionCPlugin *plugin = SESSION_C_PLUGIN (user_data);
    save_session (plugin);
    
    // Mark all documents as unmodified so gedit closes silently
    GList *docs = gedit_window_get_documents (plugin->window);
    for (GList *l = docs; l != NULL; l = l->next) {
        GeditDocument *doc = GEDIT_DOCUMENT (l->data);
        gtk_text_buffer_set_modified (GTK_TEXT_BUFFER (doc), FALSE);
    }
    g_list_free (docs);
    
    return FALSE;
}

static void session_c_plugin_activate (GeditWindowActivatable *activatable) {
	SessionCPlugin *plugin = SESSION_C_PLUGIN (activatable);
    g_signal_connect (plugin->window, "delete-event", G_CALLBACK (on_delete_event), plugin);
    restore_session (plugin);
}

static void session_c_plugin_deactivate (GeditWindowActivatable *a) {}
static void session_c_plugin_init (SessionCPlugin *p) { p->is_restoring = FALSE; }
static void session_c_plugin_update_state (GeditWindowActivatable *a) {}
static void session_c_plugin_set_property (GObject *o, guint id, const GValue *v, GParamSpec *p) {
    if (id == 1) SESSION_C_PLUGIN(o)->window = GEDIT_WINDOW(g_value_dup_object(v));
}
static void session_c_plugin_get_property (GObject *o, guint id, GValue *v, GParamSpec *p) {
    if (id == 1) g_value_set_object(v, SESSION_C_PLUGIN(o)->window);
}
static void session_c_plugin_class_init (SessionCPluginClass *k) {
	GObjectClass *oc = G_OBJECT_CLASS (k);
	oc->set_property = session_c_plugin_set_property; oc->get_property = session_c_plugin_get_property;
	g_object_class_override_property (oc, 1, "window");
}
static void session_c_plugin_class_finalize (SessionCPluginClass *k) {}
static void session_c_plugin_window_activatable_iface_init (GeditWindowActivatableInterface *i) {
	i->activate = session_c_plugin_activate; i->deactivate = session_c_plugin_deactivate; i->update_state = session_c_plugin_update_state;
}
G_MODULE_EXPORT void peas_register_types (PeasObjectModule *m) {
	session_c_plugin_register_type (G_TYPE_MODULE (m));
	peas_object_module_register_extension_type (m, GEDIT_TYPE_WINDOW_ACTIVATABLE, SESSION_TYPE_C_PLUGIN);
}
