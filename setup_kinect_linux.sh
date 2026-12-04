#!/bin/bash
set -e

# ==============================================================================
# Setup script for Kinect v1 on Linux (Ubuntu, Debian, Fedora, Arch, etc.)
# Requires root privileges (sudo)
# ==============================================================================

if [ "$EUID" -ne 0 ]; then
  echo "Please run this script as root or with sudo:"
  echo "  sudo ./setup_kinect_linux.sh"
  exit 1
fi

# Reversible uninstallation flag
if [ "$1" = "--uninstall" ]; then
  echo "=============================================="
  echo " Removing Kinect v1 Linux configuration..."
  echo "=============================================="
  rm -f /etc/udev/rules.d/51-kinect.rules
  rm -f /etc/modprobe.d/kinect-blacklist.conf
  rm -f /etc/tmpfiles.d/kinect-usbfs.conf
  rm -f /etc/modprobe.d/kinect-usbfs.conf
  if command -v udevadm > /dev/null 2>&1; then
    udevadm control --reload-rules || true
    udevadm trigger --subsystem-match=usb --subsystem-match=sound || true
  fi
  echo "[OK] Kinect v1 rules, driver blacklist, and persistence files removed successfully."
  exit 0
fi

echo "=============================================="
echo " Configuring Kinect v1 support for Linux"
echo "=============================================="

# 1. Install udev rules (permissions + PulseAudio/PipeWire ignore + disable USB autosuspend across parent hubs)
echo "[1/4] Configuring udev rules in /etc/udev/rules.d/51-kinect.rules..."
cat << 'EOF' > /etc/udev/rules.d/51-kinect.rules
# --- 1. Unprivileged USB permissions (kept separate from TEST=="power/control" so permissions always apply) ---
# Kinect v1 (Xbox 360 - Model 1414)
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02b0", MODE="0666", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ad", MODE="0666", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ae", MODE="0666", TAG+="uaccess"

# Kinect for Windows v1 (Model 1473 / K4W - including alternate audio PIDs)
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c2", MODE="0666", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02be", MODE="0666", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bf", MODE="0666", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c3", MODE="0666", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bb", MODE="0666", TAG+="uaccess"

# --- 2. Prevent PulseAudio / PipeWire (ACP) / ModemManager from claiming Kinect audio subdevices ---
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ad", ENV{ID_MM_DEVICE_IGNORE}="1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02be", ENV{ID_MM_DEVICE_IGNORE}="1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c3", ENV{ID_MM_DEVICE_IGNORE}="1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bb", ENV{ID_MM_DEVICE_IGNORE}="1"
SUBSYSTEM=="sound", ATTRS{idVendor}=="045e", ATTRS{idProduct}=="02ad", ENV{PULSE_IGNORE}="1", ENV{ACP_IGNORE}="1"
SUBSYSTEM=="sound", ATTRS{idVendor}=="045e", ATTRS{idProduct}=="02be", ENV{PULSE_IGNORE}="1", ENV{ACP_IGNORE}="1"
SUBSYSTEM=="sound", ATTRS{idVendor}=="045e", ATTRS{idProduct}=="02c3", ENV{PULSE_IGNORE}="1", ENV{ACP_IGNORE}="1"
SUBSYSTEM=="sound", ATTRS{idVendor}=="045e", ATTRS{idProduct}=="02bb", ENV{PULSE_IGNORE}="1", ENV{ACP_IGNORE}="1"

# --- 3. Disable USB autosuspend on Kinect devices, internal NEC hub (0409:005a), and ancestor hubs/xHCI ---
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02b0", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02b0", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02b0", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02b0", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"

SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ad", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ad", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ad", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ad", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"

SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ae", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ae", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ae", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02ae", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"

SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c2", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c2", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c2", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c2", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"

SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02be", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02be", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02be", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02be", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"

SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bf", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bf", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bf", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bf", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"

SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c3", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c3", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c3", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02c3", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"

SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bb", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bb", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bb", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="02bb", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"

SUBSYSTEM=="usb", ATTR{idVendor}=="0409", ATTR{idProduct}=="005a", TEST=="power/control", ATTR{power/control}="on"
SUBSYSTEM=="usb", ATTR{idVendor}=="0409", ATTR{idProduct}=="005a", TEST=="power/autosuspend_delay_ms", ATTR{power/autosuspend_delay_ms}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="0409", ATTR{idProduct}=="005a", TEST=="power/autosuspend", ATTR{power/autosuspend}="-1"
SUBSYSTEM=="usb", ATTR{idVendor}=="0409", ATTR{idProduct}=="005a", RUN+="/bin/sh -c 'p=/sys$devpath; while [ \"$p\" != \"/sys/devices\" ] && [ \"$p\" != \"/\" ]; do [ -w \"$p/power/control\" ] && echo on > \"$p/power/control\" 2>/dev/null || true; [ -w \"$p/power/autosuspend_delay_ms\" ] && echo -1 > \"$p/power/autosuspend_delay_ms\" 2>/dev/null || true; p=$(dirname \"$p\"); done'"
EOF

# Reload udev rules
if command -v udevadm > /dev/null 2>&1; then
  udevadm control --reload-rules || true
  udevadm trigger --subsystem-match=usb --subsystem-match=sound || true
  echo "[OK] udev rules installed (all PIDs, parent hub autosuspend disabled) and reloaded."
else
  echo "[WARN] udevadm not found; please restart the system to apply rules."
fi

# 2. Prevent gspca_kinect kernel webcam driver from claiming the camera interface
echo "[2/4] Blacklisting gspca_kinect kernel module (/etc/modprobe.d/kinect-blacklist.conf)..."
mkdir -p /etc/modprobe.d
cat << 'EOF' > /etc/modprobe.d/kinect-blacklist.conf
# Prevent Linux V4L2 webcam driver from seizing Kinect camera before libfreenect/libusb
blacklist gspca_kinect
EOF
if command -v modprobe > /dev/null 2>&1; then
  modprobe -r gspca_kinect 2>/dev/null || true
fi
echo "[OK] gspca_kinect blacklisted and unloaded (if present)."

# 3. Increase USB buffer memory in runtime (usbfs_memory_mb=128 minimum, preserving 0=unlimited or >128)
echo "[3/4] Checking kernel USB buffer memory (usbfs_memory_mb)..."
CURRENT_USB_MB=""
if [ -f /sys/module/usbcore/parameters/usbfs_memory_mb ]; then
  CURRENT_USB_MB=$(cat /sys/module/usbcore/parameters/usbfs_memory_mb 2>/dev/null || echo "")
fi

if [ "$CURRENT_USB_MB" = "0" ]; then
  echo "[OK] USB buffer memory is unlimited (0 MB); preserving existing configuration."
elif [ -n "$CURRENT_USB_MB" ] && [ "$CURRENT_USB_MB" -ge 128 ] 2>/dev/null; then
  echo "[OK] USB buffer memory already >= 128 MB (${CURRENT_USB_MB} MB); preserving existing configuration."
else
  if [ -f /sys/module/usbcore/parameters/usbfs_memory_mb ]; then
    echo 128 > /sys/module/usbcore/parameters/usbfs_memory_mb
    echo "[OK] USB buffer memory temporarily set to 128 MB."
  else
    echo "[WARN] usbcore module parameter path not available at runtime."
  fi

  # 4. Configure non-invasive persistence for usbfs_memory_mb=128 (multi-distro standard)
  echo "[4/4] Configuring non-invasive persistence for usbfs_memory_mb=128..."

  PERSIST_OK=false

  if command -v systemd-tmpfiles > /dev/null 2>&1; then
    mkdir -p /etc/tmpfiles.d
    echo "w /sys/module/usbcore/parameters/usbfs_memory_mb - - - - 128" > /etc/tmpfiles.d/kinect-usbfs.conf
    systemd-tmpfiles --create /etc/tmpfiles.d/kinect-usbfs.conf 2>/dev/null || true
    echo "[OK] systemd-tmpfiles configured (/etc/tmpfiles.d/kinect-usbfs.conf)."
    PERSIST_OK=true
  fi

  if [ -d /etc/modprobe.d ]; then
    echo "options usbcore usbfs_memory_mb=128" > /etc/modprobe.d/kinect-usbfs.conf
    echo "[OK] File /etc/modprobe.d/kinect-usbfs.conf configured (applies if usbcore is a module)."
  fi

  if [ "$PERSIST_OK" = true ]; then
    echo "[OK] Non-invasive persistence configured via systemd-tmpfiles."
  else
    echo "[WARN] systemd-tmpfiles not available. USB buffer may require manual reset after reboot."
  fi
fi

if command -v ldconfig > /dev/null 2>&1; then
  if ! ldconfig -p 2>/dev/null | grep -q "libusb-1.0.so.0"; then
    echo "[WARN] libusb-1.0.so.0 was not found in host library cache (install libusb-1.0-0)."
  fi
fi

echo ""
echo "=============================================="
echo " Configuration complete."
echo " IMPORTANT RECOMMENDATIONS:"
echo " 1. If your computer has USB 3.0 (blue/red) and USB 2.0 (black) ports,"
echo "    ALWAYS connect the Kinect v1 to a native USB 2.0 port or a USB 2.0 HUB."
echo " 2. Ensure the Kinect external 12V power supply adapter is plugged into the wall."
echo " 3. If the Kinect was already plugged in, unplug and re-plug its USB cable once"
echo "    so the new permissions and audio-ignore udev rules take effect."
echo "=============================================="
