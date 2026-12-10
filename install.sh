
#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SOURCE="$SCRIPT_DIR/pmail.cpp"

OS="$(uname -s)"
ARCH="$(uname -m)"

echo "Detecting operating system..."

case "$OS" in
    Linux)
        PLATFORM="Linux"
        DATA_DIR="$HOME/.local/share/pmail"
        BIN_DIR="$HOME/.local/bin"
        ;;
    Darwin)
        PLATFORM="macOS"
        DATA_DIR="$HOME/Library/Application Support/pmail"
        BIN_DIR="$HOME/.local/bin"
        ;;
    *)
        echo "Unsupported OS: $OS"
        echo "Supported: Linux, macOS"
        exit 1
        ;;
esac

echo "OS: $PLATFORM"
echo "Architecture: $ARCH"

if [ ! -f "$SOURCE" ]; then
    echo "Error: pmail.cpp not found."
    exit 1
fi

# Detect compiler
if command -v clang++ >/dev/null 2>&1; then
    CXX="clang++"
elif command -v g++ >/dev/null 2>&1; then
    CXX="g++"
else
    echo "Error: No C++ compiler found."

    case "$PLATFORM" in
        Linux)
            if command -v apt >/dev/null 2>&1; then
                echo "Install with: sudo apt install build-essential"
            elif command -v dnf >/dev/null 2>&1; then
                echo "Install with: sudo dnf install gcc-c++"
            elif command -v pacman >/dev/null 2>&1; then
                echo "Install with: sudo pacman -S base-devel"
            fi
            ;;
        macOS)
            echo "Install with: xcode-select --install"
            ;;
    esac

    exit 1
fi

echo "Compiler: $CXX"

mkdir -p "$DATA_DIR" "$BIN_DIR"

echo "Compiling..."

"$CXX" -std=c++17 -O2 "$SOURCE" \
    -o "$DATA_DIR/pmail-core.tmp"

mv "$DATA_DIR/pmail-core.tmp" "$DATA_DIR/pmail-core"

# Create command wrapper
cat > "$BIN_DIR/pmail" <<EOF
#!/usr/bin/env bash
exec "$DATA_DIR/pmail-core" "\$@"
EOF

chmod +x "$BIN_DIR/pmail"

# Configure PATH
SHELL_NAME="$(basename "${SHELL:-bash}")"

case "$SHELL_NAME" in
    zsh)
        RC="$HOME/.zshrc"
        ;;
    bash)
        if [ "$PLATFORM" = "macOS" ]; then
            RC="$HOME/.bash_profile"
        else
            RC="$HOME/.bashrc"
        fi
        ;;
    *)
        RC=""
        ;;
esac

if [ -n "$RC" ]; then
    mkdir -p "$(dirname "$RC")"
    touch "$RC"

    if ! grep -Fq 'export PATH="$HOME/.local/bin:$PATH"' "$RC"; then
        echo 'export PATH="$HOME/.local/bin:$PATH"' >> "$RC"
    fi
fi

echo
echo "=============================="
echo "pmail installed successfully!"
echo "OS: $PLATFORM"
echo "Architecture: $ARCH"
echo "Compiler: $CXX"
echo "Binary: $DATA_DIR/pmail-core"
echo "Command: $BIN_DIR/pmail"
echo "=============================="

export PATH="$BIN_DIR:$PATH"

echo
echo "Try:"
echo "  pmail --version"
echo "  pmail --help"

