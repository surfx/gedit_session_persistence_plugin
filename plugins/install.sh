#!/bin/bash

# Pegar o diretório real onde o script está localizado
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PLUGIN_DIR="$SCRIPT_DIR/session_persistence"
INSTALL_DIR="$HOME/.local/share/gedit/plugins"
ICON_DIR="$HOME/.local/share/icons/hicolor/48x48/apps"

echo "🔨 Compilando Plugin Session Persistence..."

# Pegar flags via pkg-config
CFLAGS=$(pkg-config --cflags gedit libpeas-1.0 gtk+-3.0 libgedit-tepl-6)
LIBS=$(pkg-config --libs gedit libpeas-1.0 gtk+-3.0 libgedit-tepl-6)

# Compilar
gcc -fPIC -shared "$PLUGIN_DIR/session_persistence.c" -o "$PLUGIN_DIR/libsession_persistence.so" $CFLAGS $LIBS

if [ $? -eq 0 ]; then
    echo "✅ Compilação bem-sucedida."
else
    echo "❌ Erro na compilação."
    exit 1
fi

echo "📂 Instalando arquivos do plugin em $INSTALL_DIR..."
mkdir -p "$INSTALL_DIR"
cp "$PLUGIN_DIR/session_persistence.plugin" "$INSTALL_DIR/"
cp "$PLUGIN_DIR/libsession_persistence.so" "$INSTALL_DIR/"
cp "$PLUGIN_DIR/save_session.png" "$INSTALL_DIR/"

echo "🎨 Instalando ícone personalizado..."
mkdir -p "$ICON_DIR"
cp "$PLUGIN_DIR/save_session.png" "$ICON_DIR/save_session.png"

# Atualizar o cache de ícones do usuário
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "$HOME/.local/share/icons/hicolor" >/dev/null 2>&1
fi

echo "🚀 Pronto! Reinicie o gedit e ative o plugin 'Session Persistence' nas Preferências."
