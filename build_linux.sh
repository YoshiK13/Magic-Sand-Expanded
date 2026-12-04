#!/bin/bash
set -e

# ==============================================================================
# Linux Build Script for Magic Sand (AppImage Generator - OF 0.12.1 / Ubuntu 22.04)
# ==============================================================================
# Features:
# 1. Reproducible build using Docker on Ubuntu 22.04 (glibc 2.35+, GCC 11, C++17).
# 2. openFrameworks 0.12.1 + GLFW 3.3+ + OpenCV 4 + OpenGL 3.2 Core (with --gl2 fallback).
# 3. Portable Multi-OS addon patch script (patches/patch_addons_of012.sh).
# 4. Mutable user data management (~/Magic-Sand/data or portable ./data):
#    Bypasses read-only AppImage filesystem (SquashFS), allowing loading and
#    saving calibrations, configuration XMLs, colormaps, and game scores.
# 5. Automated system permission setup and USB buffer memory tuning for Kinect
#    on first launch (or via ./Magic-Sand-x86_64.AppImage --setup-kinect).
# 6. Strict hardware/driver library filtering for universal compatibility across
#    any CPU (Intel/AMD) and GPU (NVIDIA proprietary, AMD Mesa, Intel Mesa).
# ==============================================================================

# Initial checks for host environment
echo "==> Checking host dependencies..."
if ! command -v docker > /dev/null 2>&1; then
    echo "ERROR: Docker is not installed on this system. Please install it to proceed."
    exit 1
fi

if ! docker info > /dev/null 2>&1; then
    echo "ERROR: Docker service is not running or the current user lacks permissions to access it."
    echo "Try starting the service (e.g., 'sudo systemctl start docker') or adding your user to the 'docker' group."
    exit 1
fi

if [ ! -f "setup_kinect_linux.sh" ]; then
    echo "ERROR: File setup_kinect_linux.sh not found in the current directory."
    exit 1
fi

# Clean up temporary build files on exit
cleanup() {
    rm -f Dockerfile.build build_inside_docker.sh
}
trap cleanup EXIT INT TERM

echo "==> [1/4] Generating Dockerfile.build..."
cat << 'DOCKER_EOF' > Dockerfile.build
FROM ubuntu:22.04

# Avoid interactive prompts during package installation
ENV DEBIAN_FRONTEND=noninteractive

# Install compilation and packaging dependencies
RUN apt-get update && apt-get install -y \
    wget \
    curl \
    git \
    build-essential \
    pkg-config \
    sudo \
    fuse \
    file \
    imagemagick \
    ca-certificates \
    lsb-release \
    libopencv-dev \
    && rm -rf /var/lib/apt/lists/*

# Download and install openFrameworks 0.12.1
WORKDIR /opt
RUN wget -q https://github.com/openframeworks/openFrameworks/releases/download/0.12.1/of_v0.12.1_linux64_gcc6_release.tar.gz -O of_v0.12.1.tar.gz && \
    tar -xzf of_v0.12.1.tar.gz && \
    mv of_v0.12.1_linux64* of && \
    rm of_v0.12.1.tar.gz

WORKDIR /opt/of/scripts/linux
RUN ./download_libs.sh

WORKDIR /opt/of/scripts/linux/ubuntu
RUN apt-get remove -y libunwind-14 || true && \
    ./install_dependencies.sh -y && \
    (./install_codecs.sh -y || true)

WORKDIR /opt/of/libs/openFrameworksCompiled/project
ENV OF_ROOT=/opt/of
RUN python3 -c "import pathlib; [p.write_text(p.read_text(encoding='utf-8').replace('\U0001f4be ','').replace('\U0001f4bf ','').replace('\U0001f517 ','').replace('\U0001f4be','').replace('\U0001f4bf','').replace('\U0001f517',''), encoding='utf-8') for p in pathlib.Path('/opt/of/libs/openFrameworksCompiled/project/makefileCommon').glob('*.mk')]" && \
    make -j$(nproc)

# Download required addons for Magic Sand (latest master branches compatible with OF 0.12 / OpenCV 4)
WORKDIR /opt/of/addons
RUN git clone https://github.com/kylemcdonald/ofxCv.git && git -C ofxCv checkout 209a3986a8f8e1928c7a11f6e1c5d8ea5406e639 && \
    git clone https://github.com/braitsch/ofxParagraph.git && git -C ofxParagraph checkout 41dbfd2e07e00e358629d470dd1b6f986dee2b70 && \
    git clone https://github.com/thomwolf/ofxDatGui.git && git -C ofxDatGui checkout 0c2230afa68fe5dea822932f6b4c178778af9440 && \
    git clone https://github.com/braitsch/ofxModal.git && git -C ofxModal checkout 71bfaa283407bbe58b921fd581d8665f21cf5eb8

# Download linuxdeploy and appimagetool
WORKDIR /opt/appimage
RUN wget -q https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage && \
    chmod +x linuxdeploy-x86_64.AppImage
RUN wget -q https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage && \
    chmod +x appimagetool-x86_64.AppImage

WORKDIR /workspace

CMD ["/workspace/build_inside_docker.sh"]
DOCKER_EOF

echo "==> [2/4] Generating container build script (build_inside_docker.sh)..."
cat << 'DOCKER_EOF' > build_inside_docker.sh
#!/bin/bash
set -e

export OF_ROOT=/opt/of

# Restore host ownership of generated artifacts on exit so local Git/editor saves never fail
fix_ownership() {
    if [ -n "$HOST_UID" ] && [ -n "$HOST_GID" ]; then
        chown -R "${HOST_UID}:${HOST_GID}" \
            /workspace/obj \
            /workspace/AppDir \
            /workspace/bin/Magic-Sand \
            /workspace/bin/libfmod* \
            /workspace/bin/libs \
            /workspace/Magic-Sand-x86_64.AppImage 2>/dev/null || true
    fi
}
trap fix_ownership EXIT INT TERM

# Clean objects from previous compilations
rm -rf obj

# Apply Multi-OS addon patches for OF 0.12.1 + C++17 + K4W Kinect
if [ -f /workspace/patches/patch_addons_of012.sh ]; then
    bash /workspace/patches/patch_addons_of012.sh /opt/of/addons
fi

# Strip decorative emojis from openFrameworks 0.12.1 Makefile output in existing container images
python3 - << 'PYEOF'
import pathlib
mk_dir = pathlib.Path('/opt/of/libs/openFrameworksCompiled/project/makefileCommon')
tokens = ('\U0001f4be ', '\U0001f4bf ', '\U0001f517 ', '\U0001f4be', '\U0001f4bf', '\U0001f517')
if mk_dir.is_dir():
    for mk in mk_dir.glob('*.mk'):
        text = mk.read_text(encoding='utf-8', errors='replace')
        updated = text
        for tok in tokens:
            updated = updated.replace(tok, '')
        if updated != text:
            mk.write_text(updated, encoding='utf-8')
PYEOF

echo "Compiling Magic-Sand..."
make APPNAME=Magic-Sand -j$(nproc)

# Ensure consistent executable binary name and remove any stale bin/workspace
if [ -f bin/workspace ]; then
    if [ ! -f bin/Magic-Sand ]; then
        mv bin/workspace bin/Magic-Sand
    else
        rm -f bin/workspace
    fi
fi

echo "Structuring AppDir..."
rm -rf AppDir
mkdir -p AppDir/usr/bin
mkdir -p AppDir/usr/share/applications
mkdir -p AppDir/usr/share/icons/hicolor/256x256/apps
mkdir -p AppDir/usr/share/magic-sand/data

# 1. Copy executable binary
cp bin/Magic-Sand AppDir/usr/bin/

# 2. Copy master data template to usr/share/magic-sand/data (never bake local calibration/kinect settings)
mkdir -p AppDir/usr/share/magic-sand/data
cp -r bin/data/. AppDir/usr/share/magic-sand/data/
rm -f AppDir/usr/share/magic-sand/data/settings/calibration.xml AppDir/usr/share/magic-sand/data/settings/kinectProjectorSettings.xml

# 3. Include Kinect system permissions setup script
cp /workspace/setup_kinect_linux.sh AppDir/usr/bin/setup_kinect_linux.sh
chmod +x AppDir/usr/bin/setup_kinect_linux.sh

# 4. Generate desktop entry file
cat << 'DESKTOP_EOF' > AppDir/usr/share/applications/magicsand.desktop
[Desktop Entry]
Name=Magic Sand
Exec=Magic-Sand
Icon=magicsand
Type=Application
Categories=Game;Education;
Terminal=false
PrefersNonDefaultGPU=true
DESKTOP_EOF

# 5. Extract high-resolution application icon
convert /workspace/icon.ico[5] AppDir/usr/share/icons/hicolor/256x256/apps/magicsand.png 2>/dev/null || \
convert /workspace/icon.ico[0] AppDir/usr/share/icons/hicolor/256x256/apps/magicsand.png

# 6. Bundle shared libraries using linuxdeploy
echo "Bundling shared libraries with linuxdeploy..."
export APPIMAGE_EXTRACT_AND_RUN=1
/opt/appimage/linuxdeploy-x86_64.AppImage \
    --appdir AppDir \
    -d AppDir/usr/share/applications/magicsand.desktop \
    -i AppDir/usr/share/icons/hicolor/256x256/apps/magicsand.png \
    -e AppDir/usr/bin/Magic-Sand

# 6b. SYSTEM / HARDWARE LIBRARY PURGE
# ============================================================================
# These low-level libraries must NEVER be bundled inside an AppImage.
# They must be provided by the host system to maintain compatibility with
# the host kernel, GPU drivers (NVIDIA/AMD/Intel), and the USB subsystem.
#
# Reference: https://github.com/AppImage/pkg2appimage/blob/master/excludelist
# ============================================================================
echo "Purging system/hardware libraries that must come from the host..."

# --- Hardware and kernel (USB communication, device monitoring) ---
rm -f AppDir/usr/lib/libudev*           # Interface with systemd-udevd (netlink, must match host)
rm -f AppDir/usr/lib/libusb*            # Direct USB kernel communication (must match host)
rm -f AppDir/usr/lib/libsystemd*        # systemd IPC communication (must match host)

# --- GPU drivers (NEVER bundle - each vendor provides proprietary/Mesa drivers) ---
rm -f AppDir/usr/lib/libGL.so*          # OpenGL dispatch (NVIDIA/Mesa)
rm -f AppDir/usr/lib/libGLX.so*         # GLX dispatch
rm -f AppDir/usr/lib/libGLX_*.so*       # GLX vendor-specific (nvidia, mesa)
rm -f AppDir/usr/lib/libEGL.so*         # EGL dispatch
rm -f AppDir/usr/lib/libEGL_*.so*       # EGL vendor-specific
rm -f AppDir/usr/lib/libOpenGL*         # GLVND libOpenGL
rm -f AppDir/usr/lib/libglapi*          # Mesa internal GL API dispatch
rm -f AppDir/usr/lib/libGLdispatch*     # GLVND dispatch layer
rm -f AppDir/usr/lib/libdrm*            # Direct Rendering Manager
rm -f AppDir/usr/lib/libgbm*            # Generic Buffer Management
rm -f AppDir/usr/lib/libvulkan*         # Vulkan loader

# --- X11 / XCB / Wayland protocol (NEVER bundle - must match host Xorg/XWayland & drivers) ---
rm -f AppDir/usr/lib/libX11*
rm -f AppDir/usr/lib/libxcb*
rm -f AppDir/usr/lib/libXext*
rm -f AppDir/usr/lib/libXrandr*
rm -f AppDir/usr/lib/libXi*
rm -f AppDir/usr/lib/libXcursor*
rm -f AppDir/usr/lib/libXinerama*
rm -f AppDir/usr/lib/libXxf86vm*
rm -f AppDir/usr/lib/libXfixes*
rm -f AppDir/usr/lib/libXdamage*
rm -f AppDir/usr/lib/libXcomposite*
rm -f AppDir/usr/lib/libXrender*
rm -f AppDir/usr/lib/libXau*
rm -f AppDir/usr/lib/libXdmcp*
rm -f AppDir/usr/lib/libxshmfence*
rm -f AppDir/usr/lib/libwayland*
rm -f AppDir/usr/lib/libxkbcommon*

# --- C++ / GCC runtime (NEVER bundle - avoids GLIBCXX mismatch with host Mesa LLVM / NVIDIA) ---
rm -f AppDir/usr/lib/libstdc++.so*
rm -f AppDir/usr/lib/libgcc_s.so*
rm -f AppDir/usr/lib/libgomp.so*

# --- Core glibc runtime (NEVER bundle) ---
rm -f AppDir/usr/lib/libc.so*
rm -f AppDir/usr/lib/libpthread*
rm -f AppDir/usr/lib/libdl*
# Note: Use specific patterns for librt so librtmp.so is NOT accidentally purged
rm -f AppDir/usr/lib/librt.so* AppDir/usr/lib/librt-*.so
rm -f AppDir/usr/lib/libm.so*
rm -f AppDir/usr/lib/ld-linux*

# --- Host GLib / compression / ELF / FFI stack (avoid symbol conflicts with host Mesa LLVM, Wayland, GTK/GIO) ---
rm -f AppDir/usr/lib/libglib-2.0*
rm -f AppDir/usr/lib/libgobject-2.0*
rm -f AppDir/usr/lib/libgmodule-2.0*
rm -f AppDir/usr/lib/libgio-2.0*
rm -f AppDir/usr/lib/libffi*
rm -f AppDir/usr/lib/libzstd*
rm -f AppDir/usr/lib/libelf*
rm -f AppDir/usr/lib/libdw*
rm -f AppDir/usr/lib/liblzma*
rm -f AppDir/usr/lib/libpcre*
rm -f AppDir/usr/lib/libp11-kit*

echo "[OK] System library purge complete."

# 6c. Automated post-purge audit
FORBIDDEN_LIBS=$(find AppDir/usr/lib -maxdepth 1 \( -type f -o -type l \) -printf '%f\n' | grep -E '^(libGL\.|libGLX|libEGL|libOpenGL|libglapi|libGLdispatch|libdrm|libgbm|libvulkan|libX11|libxcb|libXext|libXrandr|libXi\.|libXcursor|libXinerama|libXxf86vm|libXfixes|libXdamage|libXcomposite|libXrender|libXau|libXdmcp|libxshmfence|libwayland|libxkbcommon|libstdc\+\+\.|libgcc_s\.|libgomp\.|libusb|libudev|libsystemd|libglib-2\.0|libgobject-2\.0|libgmodule-2\.0|libgio-2\.0|libffi\.|libzstd\.|libelf\.|libdw\.|liblzma\.|libpcre2?\.|libp11-kit\.)' || true)
if [ -n "$FORBIDDEN_LIBS" ]; then
    echo "ERROR: Forbidden host libraries still present in AppDir/usr/lib:"
    echo "$FORBIDDEN_LIBS"
    exit 1
fi
echo "[OK] Post-purge AppDir library audit passed."

# 7. Generate custom AppRun launcher with mutable data handling and Kinect setup
echo "Generating AppRun launcher script..."
rm -f AppDir/AppRun
cat << 'APPRUN_EOF' > AppDir/AppRun
#!/bin/bash
HERE="$(dirname "$(readlink -f "${0}")")"
# If HERE resolves inside a subdirectory, point to AppDir root
if [ ! -d "$HERE/usr/bin" ]; then
    if [ -d "$HERE/../usr/bin" ]; then
        HERE="$(readlink -f "$HERE/..")"
    elif [ -d "$HERE/../../usr/bin" ]; then
        HERE="$(readlink -f "$HERE/../..")"
    fi
fi
export APPDIR="$HERE"
export PATH="$HERE/usr/bin:$PATH"

# NOTE: LD_LIBRARY_PATH is intentionally NOT exported anywhere in AppRun.
# AppDir/usr/bin/Magic-Sand uses DT_RUNPATH=$ORIGIN/../lib (and bundled .so
# files use $ORIGIN), preventing bundled libraries from overriding host
# Mesa/LLVM, Wayland, GTK, or system utilities.

# ==============================================================================
# Smart Multi-GPU Selection & CLI Flags
# ==============================================================================
GPU_MODE="auto"
RUN_DIAGNOSTICS=false
RUN_SETUP=false
RUN_UNINSTALL=false
APP_ARGS=()

print_usage() {
    cat << 'USAGE_EOF'
Magic Sand AppImage Launcher

Usage: Magic-Sand-x86_64.AppImage [OPTIONS]

Options:
  --gpu=auto          Use the system's active OpenGL/GLX provider (default)
  --gpu=nvidia        Force NVIDIA PRIME render offload (__GLX_VENDOR_LIBRARY_NAME=nvidia)
  --gpu=mesa          Force Mesa GLX provider (__GLX_VENDOR_LIBRARY_NAME=mesa)
  --gpu=software      Force Mesa software rasterizer (LIBGL_ALWAYS_SOFTWARE=1)
  --gl2               Force legacy OpenGL 2.1 compatibility renderer (instead of GL 3.2 Core)
  --diagnostics       Print system GPU, display session, USB/Kinect, and library linkage info, then exit
  --setup             Configure Kinect udev rules and 128 MB USB kernel buffer (alias: --setup-kinect)
  --uninstall         Remove Kinect udev rules and USB buffer config (alias: --uninstall-kinect)
  -h, --help          Show this help message and exit
USAGE_EOF
}

for arg in "$@"; do
    case "$arg" in
        --gpu=auto|--gpu=nvidia|--gpu=mesa|--gpu=software)
            GPU_MODE="${arg#--gpu=}"
            ;;
        --gl2)
            APP_ARGS+=("--gl2")
            ;;
        --diagnostics)
            RUN_DIAGNOSTICS=true
            ;;
        --setup|--setup-kinect)
            RUN_SETUP=true
            ;;
        --uninstall|--uninstall-kinect)
            RUN_UNINSTALL=true
            ;;
        -h|--help)
            print_usage
            exit 0
            ;;
        *)
            APP_ARGS+=("$arg")
            ;;
    esac
done

case "$GPU_MODE" in
    nvidia)
        export __NV_PRIME_RENDER_OFFLOAD=1
        export __GLX_VENDOR_LIBRARY_NAME=nvidia
        if [ -f /usr/share/vulkan/icd.d/nvidia_icd.json ]; then
            export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/nvidia_icd.json${VK_ICD_FILENAMES:+:$VK_ICD_FILENAMES}
        fi
        echo "[Magic Sand] GPU mode: nvidia (PRIME render offload enabled)."
        ;;
    mesa)
        unset __NV_PRIME_RENDER_OFFLOAD __VK_LAYER_NV_optimus
        export __GLX_VENDOR_LIBRARY_NAME=mesa
        echo "[Magic Sand] GPU mode: mesa (GLX vendor set to mesa)."
        ;;
    software)
        unset __NV_PRIME_RENDER_OFFLOAD __VK_LAYER_NV_optimus __GLX_VENDOR_LIBRARY_NAME
        export LIBGL_ALWAYS_SOFTWARE=1
        echo "[Magic Sand] GPU mode: software (LIBGL_ALWAYS_SOFTWARE=1)."
        ;;
    auto|*)
        echo "[Magic Sand] GPU mode: auto (using host default OpenGL provider)."
        ;;
esac

# Disable NVIDIA threaded OpenGL optimizations by default for dual-window shared-context stability
export __GL_THREADED_OPTIMIZATIONS="${__GL_THREADED_OPTIMIZATIONS:-0}"

if [ "$RUN_DIAGNOSTICS" = true ]; then
    echo "=========================================================="
    echo " Magic Sand Diagnostics"
    echo "=========================================================="
    echo "Kernel: $(uname -a)"
    if [ -f /etc/os-release ]; then
        echo "OS: $(grep -E '^(NAME|PRETTY_NAME|VERSION_ID)=' /etc/os-release | tr '\n' ' ')"
    fi
    echo "Session: XDG_SESSION_TYPE=${XDG_SESSION_TYPE:-unset} WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-unset} DISPLAY=${DISPLAY:-unset}"
    echo "GPU Mode: $GPU_MODE"
    echo "GPU Env: __NV_PRIME_RENDER_OFFLOAD=${__NV_PRIME_RENDER_OFFLOAD:-unset} __GLX_VENDOR_LIBRARY_NAME=${__GLX_VENDOR_LIBRARY_NAME:-unset} DRI_PRIME=${DRI_PRIME:-unset} LIBGL_ALWAYS_SOFTWARE=${LIBGL_ALWAYS_SOFTWARE:-unset}"
    if command -v lspci >/dev/null 2>&1; then
        echo "--- PCI Display Devices ---"
        lspci 2>/dev/null | grep -iE 'vga|3d|display' || true
    fi
    if command -v glxinfo >/dev/null 2>&1; then
        echo "--- glxinfo -B ---"
        glxinfo -B 2>&1 || true
    fi
    echo "--- USB / Kinect Hardware & Kernel Parameters ---"
    echo "usbfs_memory_mb: $(cat /sys/module/usbcore/parameters/usbfs_memory_mb 2>/dev/null || echo 'unreadable')"
    echo "gspca_kinect kernel module: $(lsmod 2>/dev/null | grep -w gspca_kinect || echo 'not loaded')"
    echo "Kinect blacklist file (/etc/modprobe.d/kinect-blacklist.conf): $([ -f /etc/modprobe.d/kinect-blacklist.conf ] && echo 'present' || echo 'missing')"
    echo "Kinect udev rules (/etc/udev/rules.d/51-kinect.rules): $([ -f /etc/udev/rules.d/51-kinect.rules ] && echo 'present' || echo 'missing')"
    if command -v lsusb >/dev/null 2>&1; then
        echo "--- lsusb (Xbox NUI / Microsoft 045e & NEC Hub 0409:005a) ---"
        lsusb 2>/dev/null | grep -iE '045e|0409:005a|kinect|xbox|nui' || echo "No Kinect USB devices detected"
        echo "--- lsusb -t (USB topology) ---"
        lsusb -t 2>/dev/null || true
    fi
    echo "--- USB/Kinect sysfs power/control ---"
    for usbdev in /sys/bus/usb/devices/*; do
        [ -f "$usbdev/idVendor" ] || continue
        vid=$(cat "$usbdev/idVendor" 2>/dev/null || true)
        pid=$(cat "$usbdev/idProduct" 2>/dev/null || true)
        if [ "$vid" = "045e" ] || { [ "$vid" = "0409" ] && [ "$pid" = "005a" ]; }; then
            pwr=$(cat "$usbdev/power/control" 2>/dev/null || echo "unknown")
            delay=$(cat "$usbdev/power/autosuspend_delay_ms" 2>/dev/null || echo "unknown")
            echo "$(basename "$usbdev") (${vid}:${pid}): power/control=$pwr autosuspend_delay_ms=$delay"
        fi
    done
    echo "--- libusb-1.0 / libgomp host availability ---"
    if command -v ldconfig >/dev/null 2>&1; then
        ldconfig -p 2>/dev/null | grep "libusb-1.0.so.0" || echo "[WARN] libusb-1.0.so.0 not found in ldconfig cache (install libusb-1.0-0 / libusb)"
        ldconfig -p 2>/dev/null | grep "libgomp.so.1" || echo "[WARN] libgomp.so.1 not found in ldconfig cache (install libgomp1 / gcc-libs)"
    fi
    echo "--- Bundled vs Host Shared Library Resolution (ldd via RUNPATH) ---"
    LDD_OUT=$(ldd "$HERE/usr/bin/Magic-Sand" 2>&1 || true)
    echo "$LDD_OUT"
    if echo "$LDD_OUT" | grep -q "not found"; then
        echo "WARNING: Missing shared libraries detected above!"
        exit 1
    fi
    echo "[OK] All shared libraries resolved cleanly."
    exit 0
fi

# ==============================================================================
# A. Selection of Mutable User Data Directory
# ==============================================================================
# Determine the physical location of the .AppImage file on the host system
if [ -n "$APPIMAGE" ]; then
    APPIMAGE_DIR="$(dirname "$(readlink -f "$APPIMAGE")")"
elif [ -n "$OWD" ]; then
    APPIMAGE_DIR="$OWD"
else
    APPIMAGE_DIR="$(dirname "$(readlink -f "$0")")"
fi

# Data directory selection priority:
# Priority 1: Manual environment variable (MAGIC_SAND_DATA or OF_DATA_PATH)
# Priority 2: Portable Mode (existing 'data' or 'Magic-Sand-Data' directory beside AppImage or in current dir)
# Priority 3: Standard Mode in User Home (~/Magic-Sand/data)

if [ -n "$MAGIC_SAND_DATA" ]; then
    DATA_ROOT="$MAGIC_SAND_DATA"
elif [ -n "$OF_DATA_PATH" ]; then
    DATA_ROOT="$OF_DATA_PATH"
elif [ -d "$APPIMAGE_DIR/data" ]; then
    DATA_ROOT="$APPIMAGE_DIR/data"
elif [ -d "$APPIMAGE_DIR/Magic-Sand-Data" ]; then
    DATA_ROOT="$APPIMAGE_DIR/Magic-Sand-Data"
elif [ -n "$OWD" ] && [ -d "$OWD/data" ] && [ ! -d "$OWD/../.git" ]; then
    DATA_ROOT="$OWD/data"
elif [ -n "$OWD" ] && [ -d "$OWD/Magic-Sand-Data" ]; then
    DATA_ROOT="$OWD/Magic-Sand-Data"
else
    DATA_ROOT="${HOME:-/home/$USER}/Magic-Sand/data"
fi

DATA_CONTAINER="$(dirname "$DATA_ROOT")"
mkdir -p "$DATA_CONTAINER" 2>/dev/null || true

# ==============================================================================
# B. Host Support and Configuration for Kinect v1
# ==============================================================================
setup_kinect_system() {
    local SCRIPT="$HERE/usr/bin/setup_kinect_linux.sh"
    if [ ! -f "$SCRIPT" ]; then
        echo "! Configuration script not found: $SCRIPT"
        return 1
    fi

    echo "=========================================================="
    echo " Configuring udev rules and USB memory for Kinect v1"
    echo "=========================================================="

    local TMP_SCRIPT
    TMP_SCRIPT=$(mktemp /tmp/magic-sand-kinect-setup.XXXXXX.sh) || {
        echo "! Unable to create temporary setup script in /tmp."
        return 1
    }
    cp -f "$SCRIPT" "$TMP_SCRIPT" && chmod 755 "$TMP_SCRIPT"

    local rc=1
    if [ "$EUID" -eq 0 ]; then
        "$TMP_SCRIPT"
        rc=$?
    elif [ -t 0 ]; then
        if command -v sudo > /dev/null 2>&1; then
            sudo "$TMP_SCRIPT"
            rc=$?
        elif command -v pkexec > /dev/null 2>&1; then
            pkexec "$TMP_SCRIPT"
            rc=$?
        else
            echo "! Neither sudo nor pkexec found. Please execute manually from a root shell: ./Magic-Sand-x86_64.AppImage --setup-kinect"
            rc=1
        fi
    elif command -v kdialog > /dev/null 2>&1; then
        if kdialog --title "Magic Sand" --yesno "System configuration required for Kinect sensor permissions and USB buffer memory.\n\nDo you want to apply this configuration now? (Requires administrator password)"; then
            if command -v pkexec > /dev/null 2>&1; then
                pkexec "$TMP_SCRIPT"
                rc=$?
            else
                kdialog --title "Magic Sand" --sorry "pkexec is not available. Please run in a terminal:\n./Magic-Sand-x86_64.AppImage --setup-kinect"
                rc=1
            fi
        fi
    elif command -v zenity > /dev/null 2>&1; then
        if zenity --question --title="Magic Sand" --text="System configuration required for Kinect sensor permissions and USB buffer memory.\n\nDo you want to apply this configuration now? (Requires administrator password)"; then
            if command -v pkexec > /dev/null 2>&1; then
                pkexec "$TMP_SCRIPT"
                rc=$?
            else
                zenity --warning --title="Magic Sand" --text="pkexec is not available. Please run in a terminal:\n./Magic-Sand-x86_64.AppImage --setup-kinect"
                rc=1
            fi
        fi
    elif command -v pkexec > /dev/null 2>&1; then
        pkexec "$TMP_SCRIPT"
        rc=$?
    else
        echo "! No terminal or GUI dialog detected to request permission elevation."
        echo "  Please execute manually from a terminal: ./Magic-Sand-x86_64.AppImage --setup-kinect"
        rc=1
    fi

    rm -f "$TMP_SCRIPT"
    return "$rc"
}

# Run setup or uninstall if explicitly requested via parameter
if [ "$RUN_SETUP" = true ]; then
    setup_kinect_system
    exit $?
fi

if [ "$RUN_UNINSTALL" = true ]; then
    UNINSTALL_SCRIPT="$HERE/usr/bin/setup_kinect_linux.sh"
    if [ ! -f "$UNINSTALL_SCRIPT" ]; then
        echo "! Configuration script not found: $UNINSTALL_SCRIPT"
        exit 1
    fi
    TMP_UNINSTALL=$(mktemp /tmp/magic-sand-kinect-uninstall.XXXXXX.sh) || exit 1
    cp -f "$UNINSTALL_SCRIPT" "$TMP_UNINSTALL" && chmod 755 "$TMP_UNINSTALL"
    rc=1
    if [ "$EUID" -eq 0 ]; then
        "$TMP_UNINSTALL" --uninstall
        rc=$?
    elif [ -t 0 ] && command -v sudo > /dev/null 2>&1; then
        sudo "$TMP_UNINSTALL" --uninstall
        rc=$?
    elif command -v pkexec > /dev/null 2>&1; then
        pkexec "$TMP_UNINSTALL" --uninstall
        rc=$?
    else
        echo "Please run from a root shell: ./Magic-Sand-x86_64.AppImage --uninstall-kinect"
        rc=1
    fi
    rm -f "$TMP_UNINSTALL"
    exit "$rc"
fi

# Check if udev rules and adequate USB buffer memory exist on the host
KINECT_RULES="/etc/udev/rules.d/51-kinect.rules"
KINECT_BLACKLIST="/etc/modprobe.d/kinect-blacklist.conf"
KINECT_PROMPT_FLAG="$DATA_CONTAINER/.kinect_prompted"

# Read current USB buffer memory (unprivileged read from sysfs; 0 means unlimited in usbcore)
CURRENT_USB_MB=$(cat /sys/module/usbcore/parameters/usbfs_memory_mb 2>/dev/null || echo "")

# Check if system setup is required:
#   1. Missing Kinect udev rules
#   2. Missing gspca_kinect blacklist config
#   3. USB buffer memory is positive and less than 128 MB (0 means unlimited)
NEEDS_SETUP=false
if [ ! -f "$KINECT_RULES" ]; then
    echo "[Magic Sand] Kinect udev rules not detected."
    NEEDS_SETUP=true
fi
if [ ! -f "$KINECT_BLACKLIST" ]; then
    echo "[Magic Sand] Kinect kernel driver blacklist ($KINECT_BLACKLIST) not detected."
    NEEDS_SETUP=true
fi
if [ -n "$CURRENT_USB_MB" ] && [ "$CURRENT_USB_MB" -gt 0 ] 2>/dev/null && [ "$CURRENT_USB_MB" -lt 128 ] 2>/dev/null; then
    echo "[Magic Sand] Current USB buffer: ${CURRENT_USB_MB} MB (128 MB recommended for Kinect)."
    NEEDS_SETUP=true
fi

if [ "$NEEDS_SETUP" = true ]; then
    if [ ! -f "$KINECT_PROMPT_FLAG" ]; then
        echo "[Magic Sand] Initiating Kinect system configuration..."
        setup_kinect_system || true
        touch "$KINECT_PROMPT_FLAG" 2>/dev/null || true
    else
        echo "[Magic Sand] WARNING: Kinect udev/blacklist/usbfs_memory_mb (${CURRENT_USB_MB:-unknown} MB) not fully configured. Run: ./Magic-Sand-x86_64.AppImage --setup-kinect"
    fi
fi

# Opportunistic runtime bump if write permissions to sysfs exist
if [ -w /sys/module/usbcore/parameters/usbfs_memory_mb ]; then
    CURRENT_USB_MB=$(cat /sys/module/usbcore/parameters/usbfs_memory_mb 2>/dev/null || echo "")
    if [ -n "$CURRENT_USB_MB" ] && [ "$CURRENT_USB_MB" -gt 0 ] 2>/dev/null && [ "$CURRENT_USB_MB" -lt 128 ] 2>/dev/null; then
        echo 128 > /sys/module/usbcore/parameters/usbfs_memory_mb 2>/dev/null || true
    fi
fi

# ==============================================================================
# C. Preparation and Synchronization of Mutable User Data
# ==============================================================================
# Ensure required directory tree
mkdir -p "$DATA_ROOT/settings"
mkdir -p "$DATA_ROOT/colorMaps"
mkdir -p "$DATA_ROOT/mapGame/Scores"
mkdir -p "$DATA_ROOT/mapGame/ReferenceData"
mkdir -p "$DATA_ROOT/mapGame/DebugFiles"
mkdir -p "$DATA_ROOT/boidGame/DebugFiles"
mkdir -p "$DATA_ROOT/DebugFiles"

# Master template data bundled inside AppImage
TEMPLATE_DATA="$HERE/usr/share/magic-sand/data"
[ ! -d "$TEMPLATE_DATA" ] && TEMPLATE_DATA="$HERE/usr/bin/data"

# Ensure existing user data directory is writable before updating assets
chmod -R u+rwX "$DATA_ROOT" 2>/dev/null || true

# Force-update immutable engine assets (shaders, GUI themes, fonts) before copying mutable files
# so upgrades from v1.5 (GL2) to v2.0 (GL3) never leave stale shaders in ~/Magic-Sand/data/
if [ -d "$TEMPLATE_DATA" ]; then
    for ASSET_DIR in "shaders" "ofxbraitsch"; do
        if [ -d "$TEMPLATE_DATA/$ASSET_DIR" ]; then
            mkdir -p "$DATA_ROOT/$ASSET_DIR"
            cp -rf "$TEMPLATE_DATA/$ASSET_DIR/." "$DATA_ROOT/$ASSET_DIR/" 2>/dev/null || true
        fi
    done
    cp -f "$TEMPLATE_DATA"/*.ttf "$DATA_ROOT/" 2>/dev/null || true
fi

# Synchronize missing master data files, preserving user changes (-n: no-clobber)
if [ -d "$TEMPLATE_DATA" ]; then
    cp -rn "$TEMPLATE_DATA/." "$DATA_ROOT/" 2>/dev/null || true
fi

# Guarantee that vital static XML configuration files exist and are not empty
# (Do NOT copy pre-baked calibration.xml or kinectProjectorSettings.xml so first-run starts clean)
for XML_REL in \
    "settings/sandSurfaceRendererSettings.xml" \
    "mapGame/ReferenceData/MapReferenceSettings.xml" \
    "colorMaps/HeightColorMap.xml"
do
    TARGET_XML="$DATA_ROOT/$XML_REL"
    SOURCE_XML="$TEMPLATE_DATA/$XML_REL"
    if [ ! -s "$TARGET_XML" ] && [ -f "$SOURCE_XML" ]; then
        mkdir -p "$(dirname "$TARGET_XML")"
        cp -f "$SOURCE_XML" "$TARGET_XML"
    fi
done

# Ensure read and write permissions for the user
chmod -R u+rwX "$DATA_ROOT" 2>/dev/null || true

# Export data path environment variable for openFrameworks
export OF_DATA_PATH="$DATA_ROOT"

echo "[Magic Sand] Active data directory: $DATA_ROOT"

# Change working directory to data container (so relative paths 'data/...' resolve)
cd "$DATA_CONTAINER"

# Execute the Magic Sand binary (uses embedded $ORIGIN/../lib RUNPATH; avoid global LD_LIBRARY_PATH)
exec "$HERE/usr/bin/Magic-Sand" "${APP_ARGS[@]}"
APPRUN_EOF
chmod +x AppDir/AppRun

# 8. Create final AppImage with appimagetool
echo "Packaging AppImage with appimagetool..."
export APPIMAGE_EXTRACT_AND_RUN=1
ARCH=x86_64 /opt/appimage/appimagetool-x86_64.AppImage AppDir Magic-Sand-x86_64.AppImage
[ ! "Magic-Sand-x86_64.AppImage" -ef "/workspace/Magic-Sand-x86_64.AppImage" ] && mv Magic-Sand-x86_64.AppImage /workspace/ || true
chmod 755 /workspace/Magic-Sand-x86_64.AppImage

echo "==> AppImage created successfully."
DOCKER_EOF
chmod +x build_inside_docker.sh

if [ "$1" = "--rebuild" ] || ! docker image inspect magic-sand-appimage-builder-of012 > /dev/null 2>&1; then
    echo "==> [3/4] Building Docker image (Ubuntu 22.04 + OF 0.12.1)..."
    docker build -t magic-sand-appimage-builder-of012 -f Dockerfile.build .
else
    echo "==> [3/4] Docker image 'magic-sand-appimage-builder-of012' found locally. Reusing (use --rebuild to force rebuild)."
fi

echo "==> [4/4] Running compilation and packaging inside Docker container..."
docker run --rm -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -v "$(pwd):/workspace" magic-sand-appimage-builder-of012

echo "=============================================================================="
echo " Build completed successfully!"
echo " Output file: Magic-Sand-x86_64.AppImage"
echo ""
echo " Usage notes:"
echo " - Mutable data: Saved and loaded from ~/Magic-Sand/data/"
echo "   (or ./data directory beside AppImage when portable mode is used)."
echo " - First launch: Will request elevated permissions to configure"
echo "   Kinect udev rules and USB buffer memory."
echo " - Manual Kinect setup can also be triggered via:"
echo "   ./Magic-Sand-x86_64.AppImage --setup (or --setup-kinect)"
echo "=============================================================================="
