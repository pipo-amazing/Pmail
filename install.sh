
#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SOURCE="$SCRIPT_DIR/pmail.cpp"

INSTALL_DIR="$HOME/.local/bin"
DATA_DIR="$HOME/.local/share/pmail"
BINARY="$DATA_DIR/pmail-core"

CXX="${CXX:-c++}"

if ! command -v "$CXX" >/dev/null 2>&1; then
    echo "Error: C++ compiler not found."
    exit 1
fi

if [ ! -f "$SOURCE" ]; then
    echo "Error: pmail.cpp not found."
    exit 1
fi

mkdir -p "$INSTALL_DIR" "$DATA_DIR"

echo "Compiling..."

"$CXX" -std=c++17 -O2 "$SOURCE" -o "$BINARY.tmp"

mv "$BINARY.tmp" "$BINARY"

cat > "$INSTALL_DIR/pmail" <<'EOF'
#!/usr/bin/env bash
exec "$HOME/.local/share/pmail/pmail-core" "$@"
EOF

chmod +x "$INSTALL_DIR/pmail"

echo
echo "pmail installed successfully."
echo "Binary: $BINARY"
echo "Command: $INSTALL_DIR/pmail"

case ":$PATH:" in
    *":$INSTALL_DIR:"*)
        ;;
    *)
        echo
        echo 'Add this to your shell configuration:'
        echo 'export PATH="$HOME/.local/bin:$PATH"'
        ;;
esac
