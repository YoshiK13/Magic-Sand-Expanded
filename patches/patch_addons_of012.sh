#!/usr/bin/env bash
set -e

# Portable Multi-OS addon patch script for openFrameworks 0.12.1 + C++17/C++20
# Usage: bash patches/patch_addons_of012.sh /path/to/of/addons

ADDONS_DIR="${1:-${OF_ROOT}/addons}"

if [ -z "$ADDONS_DIR" ] || [ ! -d "$ADDONS_DIR" ]; then
    echo "ERROR: Addons directory not found: '$ADDONS_DIR'"
    echo "Pass path as first argument or set OF_ROOT."
    exit 1
fi

echo "==> Patching addons in: $ADDONS_DIR"

# 1. ofxKinect: open FREENECT_DEVICE_CAMERA only (fixes K4W Model 1473)
KINECT_CPP="$ADDONS_DIR/ofxKinect/src/ofxKinect.cpp"
if [ -f "$KINECT_CPP" ]; then
    sed -i.bak 's/FREENECT_DEVICE_MOTOR | FREENECT_DEVICE_CAMERA/FREENECT_DEVICE_CAMERA/g' "$KINECT_CPP"
    rm -f "${KINECT_CPP}.bak"
    echo "[OK] ofxKinect patched (FREENECT_DEVICE_CAMERA)"
fi

# 2. libfreenect (Linux): auto-detach kernel driver (gspca_kinect / snd_usb_audio) on all interface claims
USB_LIBUSB_C="$ADDONS_DIR/ofxKinect/libs/libfreenect/src/usb_libusb10.c"
if [ -f "$USB_LIBUSB_C" ]; then
    python3 - "$USB_LIBUSB_C" << 'PYEOF'
import re, sys
path = sys.argv[1]
with open(path, "r", encoding="utf-8", errors="replace") as f:
    lines = f.readlines()

pattern = re.compile(r'^([ \t]*)(\w+\s*=\s*)libusb_claim_interface\(([^,]+),\s*0\);')
out = []
patched = 0
for line in lines:
    m = pattern.match(line)
    if m:
        indent, _, handle = m.group(1), m.group(2), m.group(3).strip()
        prev_context = "".join(out[-4:])
        if f"libusb_set_auto_detach_kernel_driver({handle}, 1)" not in prev_context:
            out.append("#ifdef __linux__\n")
            out.append(f"{indent}libusb_set_auto_detach_kernel_driver({handle}, 1);\n")
            out.append("#endif\n")
            patched += 1
    out.append(line)

if patched > 0:
    with open(path, "w", encoding="utf-8") as f:
        f.writelines(out)
    print(f"[OK] libfreenect usb_libusb10.c patched (auto_detach_kernel_driver on {patched} interface claim(s))")
PYEOF
fi

# 3. ofxCv: C++20 forbids template-id on constructor declaration Tracker<T>()
TRACKER_H="$ADDONS_DIR/ofxCv/libs/ofxCv/include/ofxCv/Tracker.h"
if [ -f "$TRACKER_H" ]; then
    sed -i.bak 's/Tracker<T>()/Tracker()/g' "$TRACKER_H"
    rm -f "${TRACKER_H}.bak"
    echo "[OK] ofxCv Tracker.h patched (Tracker())"
fi

# 4. ofxDatGui, ofxModal, ofxParagraph: C++17/C++20 std:: qualifications and headers
python3 - "$ADDONS_DIR" << 'PYEOF'
import os, re, sys

addons_dir = sys.argv[1]

def patch_tree(addon_name):
    src_dir = os.path.join(addons_dir, addon_name, "src")
    if not os.path.isdir(src_dir):
        return
    for root, _, files in os.walk(src_dir):
        for fname in sorted(files):
            if not fname.endswith((".h", ".hpp", ".cpp")):
                continue
            fpath = os.path.join(root, fname)
            with open(fpath, "r", encoding="utf-8", errors="replace") as f:
                orig = f.read()
            text = orig

            # Qualify unique_ptr / make_unique
            if re.search(r'(?<!std::)\b(unique_ptr|make_unique)\s*<', text):
                text = re.sub(r'(?<!std::)\b(unique_ptr|make_unique)\s*<', r'std::\1<', text)
                if "#include <memory>" not in text and fname.endswith((".h", ".hpp")):
                    text = "#include <memory>\n" + text

            # Qualify setprecision
            if re.search(r'(?<!std::)\bsetprecision\s*\(', text):
                text = re.sub(r'(?<!std::)\bsetprecision\s*\(', 'std::setprecision(', text)
                if "#include <iomanip>" not in text:
                    text = "#include <iomanip>\n" + text

            # Specific std::min / std::max in ofxDatGuiTextInputField.h
            if fname == "ofxDatGuiTextInputField.h":
                text = re.sub(r'(?<!std::)\b(min|max)\(', r'std::\1(', text)
                if "#include <algorithm>" not in text:
                    text = "#include <algorithm>\n" + text

            if text != orig:
                with open(fpath, "w", encoding="utf-8") as f:
                    f.write(text)
                print(f"[OK] patched {os.path.relpath(fpath, addons_dir)}")

for addon in ("ofxDatGui", "ofxModal", "ofxParagraph"):
    patch_tree(addon)
PYEOF

echo "==> Addon patches applied."
