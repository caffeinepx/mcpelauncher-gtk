#include "ui/GoogleSignInDialog.hpp"

#include "ui/IconManager.hpp"

#include <webkit/webkit.h>

namespace bedrock {

namespace {

constexpr const char* kGoogleEmbeddedLoginUrl =
    "https://accounts.google.com/embedded/setup/v2/android"
    "?source=com.android.settings&xoauth_display_name=Android%20Phone"
    "&canFrp=1&canSk=1&lang=en&langCountry=en_us&hl=en-US&cc=us";

constexpr const char* kInjectJs = R"JS(
(function() {
    window.mm = {
        showView: function() {
            if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.mmShowView) {
                window.webkit.messageHandlers.mmShowView.postMessage("show");
            }
        },
        setAccountIdentifier: function(identifier) {
            if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.mmAccountId) {
                window.webkit.messageHandlers.mmAccountId.postMessage(String(identifier || ""));
            }
        },
        log: function(what) {
            console.log("[mm]", what);
        }
    };
})();
)JS";

struct SignInState {
    AppContext* ctx = nullptr;
    AdwDialog* dialog = nullptr;
    GtkWidget* stack = nullptr;
    WebKitWebView* webView = nullptr;
    WebKitNetworkSession* session = nullptr;

    GtkWidget* emailEntry = nullptr;
    GtkWidget* tokenEntry = nullptr;
    GtkWidget* userIdEntry = nullptr;
    GtkWidget* statusLabel = nullptr;

    std::string accountEmail;
    std::string oauthToken;
    std::string userId;
    bool finishing = false;
    std::function<void()> onSuccess;
};

void completeLogin(SignInState* st) {
    if (st->finishing || st->oauthToken.empty()) return;
    st->finishing = true;
    gtk_stack_set_visible_child_name(GTK_STACK(st->stack), "busy");
    gtk_label_set_text(GTK_LABEL(st->statusLabel), "Authenticating with Google Play…");

    st->ctx->googlePlay.signInWithOAuthTokenAsync(
        st->oauthToken, st->accountEmail, st->userId,
        [st](bool ok, const GoogleAccountInfo& acc, const std::string& err) {
            if (ok) {
                if (st->ctx->showToast) {
                    st->ctx->showToast("Signed in as " + acc.email);
                }
                if (st->onSuccess) st->onSuccess();
                adw_dialog_close(st->dialog);
            } else {
                st->finishing = false;
                gtk_stack_set_visible_child_name(GTK_STACK(st->stack), "manual");
                if (st->ctx->showToast) st->ctx->showToast("Sign-in failed: " + err);
            }
        });
}

void inspectCookies(SignInState* st) {
    if (!st->session || st->finishing) return;
    WebKitCookieManager* cm = webkit_network_session_get_cookie_manager(st->session);
    webkit_cookie_manager_get_cookies(
        cm, "https://accounts.google.com/", nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto* s = static_cast<SignInState*>(data);
            GError* err = nullptr;
            GList* cookies = webkit_cookie_manager_get_cookies_finish(WEBKIT_COOKIE_MANAGER(src), res, &err);
            if (err) {
                g_error_free(err);
                return;
            }
            for (GList* l = cookies; l != nullptr; l = l->next) {
                SoupCookie* c = static_cast<SoupCookie*>(l->data);
                const char* name = soup_cookie_get_name(c);
                const char* val = soup_cookie_get_value(c);
                if (!name || !val) continue;
                if (g_strcmp0(name, "oauth_token") == 0) {
                    s->oauthToken = val;
                } else if (g_strcmp0(name, "user_id") == 0) {
                    s->userId = val;
                }
            }
            g_list_free_full(cookies, reinterpret_cast<GDestroyNotify>(soup_cookie_free));

            if (!s->oauthToken.empty()) {
                completeLogin(s);
            }
        },
        st);
}

} // namespace

void GoogleSignInDialog::present(GtkWidget* parent,
                                 AppContext& ctx,
                                 std::function<void()> onSuccess) {
    auto* st = new SignInState();
    st->ctx = &ctx;
    st->onSuccess = std::move(onSuccess);

    st->dialog = ADW_DIALOG(adw_dialog_new());
    adw_dialog_set_title(st->dialog, "Google Play Sign-In");
    adw_dialog_set_content_width(st->dialog, 500);
    adw_dialog_set_content_height(st->dialog, 660);

    g_signal_connect(st->dialog, "closed", G_CALLBACK(+[](AdwDialog*, gpointer data) {
        auto* s = static_cast<SignInState*>(data);
        g_clear_object(&s->session);
        delete s;
    }), st);

    GtkWidget* toolbarView = adw_toolbar_view_new();
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());

    GtkWidget* manualBtn = gtk_button_new_with_label("Manual Token");
    g_signal_connect(manualBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* s = static_cast<SignInState*>(data);
        gtk_stack_set_visible_child_name(GTK_STACK(s->stack), "manual");
    }), st);
    adw_header_bar_pack_start(hb, manualBtn);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbarView), GTK_WIDGET(hb));

    st->stack = gtk_stack_new();

    // Page 1: WebKitGTK 6.0 Ephemeral Native Wayland Sign-In
    st->session = webkit_network_session_new_ephemeral();
    WebKitUserContentManager* ucm = webkit_user_content_manager_new();
    WebKitUserScript* script = webkit_user_script_new(
        kInjectJs,
        WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
        WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START,
        nullptr, nullptr);
    webkit_user_content_manager_add_script(ucm, script);
    webkit_user_script_unref(script);

    webkit_user_content_manager_register_script_message_handler(ucm, "mmShowView", nullptr);
    webkit_user_content_manager_register_script_message_handler(ucm, "mmAccountId", nullptr);

    g_signal_connect(ucm, "script-message-received::mmShowView",
                     G_CALLBACK(+[](WebKitUserContentManager*, JSCValue*, gpointer data) {
                         auto* s = static_cast<SignInState*>(data);
                         if (!s->finishing) {
                             gtk_stack_set_visible_child_name(GTK_STACK(s->stack), "web");
                         }
                     }), st);

    g_signal_connect(ucm, "script-message-received::mmAccountId",
                     G_CALLBACK(+[](WebKitUserContentManager*, JSCValue* val, gpointer data) {
                         auto* s = static_cast<SignInState*>(data);
                         if (val && jsc_value_is_string(val)) {
                             char* str = jsc_value_to_string(val);
                             if (str) {
                                 s->accountEmail = str;
                                 g_free(str);
                             }
                         }
                     }), st);

    st->webView = WEBKIT_WEB_VIEW(g_object_new(
        WEBKIT_TYPE_WEB_VIEW,
        "network-session", st->session,
        "user-content-manager", ucm,
        nullptr));
    g_object_unref(ucm);

    WebKitCookieManager* cm = webkit_network_session_get_cookie_manager(st->session);
    g_signal_connect(cm, "changed", G_CALLBACK(+[](WebKitCookieManager*, gpointer data) {
        inspectCookies(static_cast<SignInState*>(data));
    }), st);

    g_signal_connect(st->webView, "notify::uri", G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer data) {
        auto* s = static_cast<SignInState*>(data);
        const char* uri = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(obj));
        if (uri && g_str_has_suffix(uri, "#close")) {
            inspectCookies(s);
        }
    }), st);

    g_signal_connect(st->webView, "load-changed",
                     G_CALLBACK(+[](WebKitWebView*, WebKitLoadEvent ev, gpointer data) {
                         auto* s = static_cast<SignInState*>(data);
                         if (ev == WEBKIT_LOAD_FINISHED && !s->finishing) {
                             gtk_stack_set_visible_child_name(GTK_STACK(s->stack), "web");
                             inspectCookies(s);
                         }
                     }), st);

    gtk_widget_set_hexpand(GTK_WIDGET(st->webView), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(st->webView), TRUE);
    gtk_stack_add_named(GTK_STACK(st->stack), GTK_WIDGET(st->webView), "web");

    // Page 2: Busy spinner
    GtkWidget* busyBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_valign(busyBox, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(busyBox, GTK_ALIGN_CENTER);
    GtkWidget* spin = makeCompatSpinner(38);
    st->statusLabel = gtk_label_new("Loading Google Sign-In…");
    gtk_box_append(GTK_BOX(busyBox), spin);
    gtk_box_append(GTK_BOX(busyBox), st->statusLabel);
    gtk_stack_add_named(GTK_STACK(st->stack), busyBox, "busy");

    // Page 3: Manual OAuth Token fallback (matches playdl-signin-ui-qt)
    GtkWidget* manBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_top(manBox, 20);
    gtk_widget_set_margin_bottom(manBox, 20);
    gtk_widget_set_margin_start(manBox, 20);
    gtk_widget_set_margin_end(manBox, 20);

    GtkWidget* infoLbl = gtk_label_new(
        "If Google blocks embedded sign-in, you can sign in via your browser's developer tools "
        "and paste the 'oauth_token' cookie value below.");
    gtk_label_set_wrap(GTK_LABEL(infoLbl), TRUE);
    gtk_label_set_xalign(GTK_LABEL(infoLbl), 0.0f);
    gtk_widget_add_css_class(infoLbl, "bento-subtitle");
    gtk_box_append(GTK_BOX(manBox), infoLbl);

    AdwPreferencesGroup* manGrp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    st->emailEntry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->emailEntry), "Email (optional)");
    adw_preferences_group_add(manGrp, st->emailEntry);

    st->tokenEntry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->tokenEntry), "oauth_token Cookie");
    adw_preferences_group_add(manGrp, st->tokenEntry);

    st->userIdEntry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->userIdEntry), "user_id Cookie (optional)");
    adw_preferences_group_add(manGrp, st->userIdEntry);
    gtk_box_append(GTK_BOX(manBox), GTK_WIDGET(manGrp));

    GtkWidget* btnRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* backBtn = gtk_button_new_with_label("Back to Web Sign-In");
    g_signal_connect(backBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* s = static_cast<SignInState*>(data);
        gtk_stack_set_visible_child_name(GTK_STACK(s->stack), "web");
    }), st);
    GtkWidget* submitBtn = gtk_button_new_with_label("Sign In");
    gtk_widget_add_css_class(submitBtn, "suggested-action");
    gtk_widget_set_hexpand(submitBtn, TRUE);
    g_signal_connect(submitBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
        auto* s = static_cast<SignInState*>(data);
        s->accountEmail = gtk_editable_get_text(GTK_EDITABLE(s->emailEntry));
        s->oauthToken = gtk_editable_get_text(GTK_EDITABLE(s->tokenEntry));
        s->userId = gtk_editable_get_text(GTK_EDITABLE(s->userIdEntry));
        if (s->oauthToken.empty()) {
            if (s->ctx->showToast) s->ctx->showToast("Please enter the oauth_token cookie value.");
            return;
        }
        completeLogin(s);
    }), st);
    gtk_box_append(GTK_BOX(btnRow), backBtn);
    gtk_box_append(GTK_BOX(btnRow), submitBtn);
    gtk_box_append(GTK_BOX(manBox), btnRow);

    gtk_stack_add_named(GTK_STACK(st->stack), manBox, "manual");
    gtk_stack_set_visible_child_name(GTK_STACK(st->stack), "busy");

    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(toolbarView), st->stack);
    adw_dialog_set_child(st->dialog, toolbarView);
    adw_dialog_present(st->dialog, parent);

    webkit_web_view_load_uri(st->webView, kGoogleEmbeddedLoginUrl);
}

} // namespace bedrock
