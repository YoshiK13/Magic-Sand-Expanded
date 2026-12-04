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
    if grep -q "FREENECT_DEVICE_MOTOR | FREENECT_DEVICE_CAMERA" "$KINECT_CPP"; then
        sed -i.bak 's/FREENECT_DEVICE_MOTOR | FREENECT_DEVICE_CAMERA/FREENECT_DEVICE_CAMERA/g' "$KINECT_CPP"
        rm -f "${KINECT_CPP}.bak"
        echo "[OK] ofxKinect patched (FREENECT_DEVICE_CAMERA)"
    elif grep -q "FREENECT_DEVICE_CAMERA" "$KINECT_CPP"; then
        echo "[OK] ofxKinect already patched (FREENECT_DEVICE_CAMERA)"
    else
        echo "[WARN] ofxKinect pattern not found in $KINECT_CPP" >&2
    fi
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
    if grep -q "Tracker<T>()" "$TRACKER_H"; then
        sed -i.bak 's/Tracker<T>()/Tracker()/g' "$TRACKER_H"
        rm -f "${TRACKER_H}.bak"
        echo "[OK] ofxCv Tracker.h patched (Tracker())"
    elif grep -q "Tracker()" "$TRACKER_H"; then
        echo "[OK] ofxCv Tracker.h already patched (Tracker())"
    else
        echo "[WARN] ofxCv Tracker.h pattern not found in $TRACKER_H" >&2
    fi
fi

# 4. ofxDatGui, ofxModal, ofxParagraph: C++17/C++20 std:: qualifications and headers
python3 - "$ADDONS_DIR" << 'PYEOF'
import os, re, sys

addons_dir = sys.argv[1]

for expected in ("ofxCv", "ofxDatGui", "ofxModal", "ofxParagraph", "ofxKinect"):
    if not os.path.isdir(os.path.join(addons_dir, expected)):
        print(f"[WARN] Expected addon not found: {expected} in {addons_dir}", file=sys.stderr)

def insert_include(text, header_line):
    if header_line in text:
        return text
    lines = text.splitlines(keepends=True)
    nl = "\r\n" if ("\r\n" in text) else "\n"
    insert_idx = 0
    for idx, line in enumerate(lines):
        stripped = line.strip()
        if stripped.startswith("#pragma once"):
            insert_idx = idx + 1
            break
        if stripped.startswith("#ifndef "):
            # Look for matching #define on next non-empty line
            if idx + 1 < len(lines) and lines[idx + 1].strip().startswith("#define "):
                insert_idx = idx + 2
                break
        if stripped.startswith("#include "):
            insert_idx = idx
            break
    lines.insert(insert_idx, header_line + nl)
    return "".join(lines)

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
                text = insert_include(text, "#include <memory>")

            # Qualify setprecision
            if re.search(r'(?<!std::)\bsetprecision\s*\(', text):
                text = re.sub(r'(?<!std::)\bsetprecision\s*\(', 'std::setprecision(', text)
                text = insert_include(text, "#include <iomanip>")

            # Specific std::min / std::max in ofxDatGuiTextInputField.h (avoid .min( / ->max()
            if fname == "ofxDatGuiTextInputField.h":
                text = re.sub(r'(?<!std::)(?<![.>])\b(min|max)\(', r'std::\1(', text)
                text = insert_include(text, "#include <algorithm>")

            if text != orig:
                with open(fpath, "w", encoding="utf-8") as f:
                    f.write(text)
                print(f"[OK] patched {os.path.relpath(fpath, addons_dir)}")

for addon in ("ofxDatGui", "ofxModal", "ofxParagraph"):
    patch_tree(addon)

# 5. ofxModal: Fix OF 0.12.1 animation tick calculation when ofGetFrameRate() == 0 during setup(),
# prevent division-by-zero / INT_MIN off-screen modals, clean up all 5 event listeners with exact
# OF_EVENT_ORDER_AFTER_APP + 9999 priority, and allow immediate show() while an older modal is fading out.
modal_cpp = os.path.join(addons_dir, "ofxModal", "src", "ofxModalWindow.cpp")
if not os.path.isfile(modal_cpp):
    print(f"[WARN] ofxModalWindow.cpp not found at {modal_cpp}", file=sys.stderr)
else:
    with open(modal_cpp, "r", encoding="utf-8", errors="replace") as f:
        orig_modal = f.read()
    newline = "\r\n" if "\r\n" in orig_modal else "\n"
    norm = orig_modal.replace("\r\n", "\n")
    text = norm

    if "#include <algorithm>" not in text:
        text = text.replace('#include "ofxModalWindow.h"', '#include "ofxModalWindow.h"\n#include <algorithm>\n#include <cmath>', 1)

    old_ctor = """    mCancelable = true;
    mCloseButton.mouseOver = false;"""
    new_ctor = """    mVisible = false;
    mState = HIDDEN;
    mAnimation.nTicks = 0;
    mAnimation.tTicks = 6;
    mAnimation.percent = 0.0f;
    mAnimation.nOpacity = 0.0f;
    mAnimation.tOpacity = 0.7f;
    mCancelable = true;
    mCloseButton.mouseOver = false;"""
    if "mAnimation.tTicks = 6;" not in text:
        if old_ctor in text:
            text = text.replace(old_ctor, new_ctor, 1)
        else:
            print("[WARN] ofxModalWindow.cpp constructor block did not match", file=sys.stderr)

    old_set_theme = "    mAnimation.tTicks = theme->animation.speed * ofGetFrameRate();"
    new_set_theme = """    float modalFps = ofGetFrameRate();
    if (modalFps <= 1.0f) {
        modalFps = ofGetTargetFrameRate();
    }
    if (modalFps <= 1.0f) {
        modalFps = 60.0f;
    }
    mAnimation.tTicks = std::max(1, static_cast<int>(std::round(theme->animation.speed * modalFps)));"""
    if "modalFps = ofGetTargetFrameRate();" not in text:
        if old_set_theme in text:
            text = text.replace(old_set_theme, new_set_theme, 1)
        else:
            print("[WARN] ofxModalWindow.cpp setTheme block did not match", file=sys.stderr)

    old_show = """void ofxModalWindow::show()
{
// ensure we never show two at the same time //
    if (activeModal == nullptr){
        centerModal();
        mVisible = true;
        activeModal = this;
        mState = FADING_IN;
        mAnimation.nTicks = 0;
        mAnimation.percent = 0;
        ofAddListener(ofEvents().draw, this, &ofxModalWindow::onDraw, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofAddListener(ofEvents().update, this, &ofxModalWindow::onUpdate, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofAddListener(ofEvents().mouseMoved, this, &ofxModalWindow::onMouseMove, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofAddListener(ofEvents().mousePressed, this, &ofxModalWindow::onMousePress, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofAddListener(ofEvents().windowResized, this, &ofxModalWindow::onWindowResize, OF_EVENT_ORDER_AFTER_APP + 9999);
    }
}"""
    new_show = """void ofxModalWindow::show()
{
    if (activeModal != nullptr && activeModal->mState == FADING_OUT){
        ofxModalWindow* closing = activeModal;
        closing->mState = HIDDEN;
        closing->mVisible = false;
        activeModal = nullptr;
        ofRemoveListener(ofEvents().draw, closing, &ofxModalWindow::onDraw, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofRemoveListener(ofEvents().update, closing, &ofxModalWindow::onUpdate, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofRemoveListener(ofEvents().mouseMoved, closing, &ofxModalWindow::onMouseMove, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofRemoveListener(ofEvents().mousePressed, closing, &ofxModalWindow::onMousePress, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofRemoveListener(ofEvents().windowResized, closing, &ofxModalWindow::onWindowResize, OF_EVENT_ORDER_AFTER_APP + 9999);
        closing->dispatchCallbacks(ofxModalEvent::HIDDEN);
    }
// ensure we never show two at the same time //
    if (activeModal == nullptr){
        mAnimation.nTicks = 0;
        mAnimation.percent = 0;
        if (mAnimation.tTicks < 1){
            float modalFps = ofGetFrameRate();
            if (modalFps <= 1.0f) modalFps = ofGetTargetFrameRate();
            if (modalFps <= 1.0f) modalFps = 60.0f;
            float speed = (mTheme != nullptr) ? mTheme->animation.speed : 0.4f;
            mAnimation.tTicks = std::max(1, static_cast<int>(std::round(speed * modalFps)));
        }
        centerModal();
        mVisible = true;
        activeModal = this;
        mState = FADING_IN;
        ofAddListener(ofEvents().draw, this, &ofxModalWindow::onDraw, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofAddListener(ofEvents().update, this, &ofxModalWindow::onUpdate, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofAddListener(ofEvents().mouseMoved, this, &ofxModalWindow::onMouseMove, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofAddListener(ofEvents().mousePressed, this, &ofxModalWindow::onMousePress, OF_EVENT_ORDER_AFTER_APP + 9999);
        ofAddListener(ofEvents().windowResized, this, &ofxModalWindow::onWindowResize, OF_EVENT_ORDER_AFTER_APP + 9999);
    }
}"""
    if old_show in text:
        text = text.replace(old_show, new_show, 1)
    elif "closing->dispatchCallbacks(ofxModalEvent::HIDDEN);" not in text:
        print("[WARN] ofxModalWindow.cpp show() block did not match", file=sys.stderr)

    old_animate = """void ofxModalWindow::animate()
{
    mAnimation.nTicks++;
    if (mState == FADING_IN){
        mAnimation.percent = easeInOutQuad(float(mAnimation.nTicks)/mAnimation.tTicks);
    }   else if (mState == FADING_OUT) {
        mAnimation.percent = 1.0f - easeInOutQuad(float(mAnimation.nTicks)/mAnimation.tTicks);
    }
    int height = getHeight();
    mAnimation.nOpacity = mAnimation.percent * (mAnimation.tOpacity * 255);
    mModal.y = -height + mAnimation.percent * (ofGetHeight()/2 - height/2 + height);
    if (mAnimation.nTicks == mAnimation.tTicks){
        if (mState == FADING_IN){
            mState = VISIBLE;
            dispatchCallbacks(ofxModalEvent::SHOWN);
        }   else if (mState == FADING_OUT){
            mState = HIDDEN;
        // modal is closed, ok to show another one now //
            activeModal = nullptr;
            dispatchCallbacks(ofxModalEvent::HIDDEN);
            ofRemoveListener(ofEvents().draw, this, &ofxModalWindow::onDraw);
            ofRemoveListener(ofEvents().update, this, &ofxModalWindow::onUpdate);
            ofRemoveListener(ofEvents().mouseMoved, this, &ofxModalWindow::onMouseMove);
            ofRemoveListener(ofEvents().mousePressed, this, &ofxModalWindow::onMousePress);
        }
    }
// sync modal components as window moves //
    layout();
}"""
    new_animate = """void ofxModalWindow::animate()
{
    const int totalTicks = std::max(1, mAnimation.tTicks);
    mAnimation.nTicks = std::min(mAnimation.nTicks + 1, totalTicks);
    const float progress = static_cast<float>(mAnimation.nTicks) / static_cast<float>(totalTicks);
    if (mState == FADING_IN){
        mAnimation.percent = easeInOutQuad(progress);
    }   else if (mState == FADING_OUT) {
        mAnimation.percent = 1.0f - easeInOutQuad(progress);
    }
    int height = getHeight();
    mAnimation.nOpacity = mAnimation.percent * (mAnimation.tOpacity * 255);
    mModal.y = -height + mAnimation.percent * (ofGetHeight()/2 - height/2 + height);
    if (mAnimation.nTicks >= totalTicks){
        if (mState == FADING_IN){
            mState = VISIBLE;
            dispatchCallbacks(ofxModalEvent::SHOWN);
        }   else if (mState == FADING_OUT){
            mState = HIDDEN;
            mVisible = false;
        // modal is closed, ok to show another one now //
            activeModal = nullptr;
            ofRemoveListener(ofEvents().draw, this, &ofxModalWindow::onDraw, OF_EVENT_ORDER_AFTER_APP + 9999);
            ofRemoveListener(ofEvents().update, this, &ofxModalWindow::onUpdate, OF_EVENT_ORDER_AFTER_APP + 9999);
            ofRemoveListener(ofEvents().mouseMoved, this, &ofxModalWindow::onMouseMove, OF_EVENT_ORDER_AFTER_APP + 9999);
            ofRemoveListener(ofEvents().mousePressed, this, &ofxModalWindow::onMousePress, OF_EVENT_ORDER_AFTER_APP + 9999);
            ofRemoveListener(ofEvents().windowResized, this, &ofxModalWindow::onWindowResize, OF_EVENT_ORDER_AFTER_APP + 9999);
            dispatchCallbacks(ofxModalEvent::HIDDEN);
        }
    }
// sync modal components as window moves //
    layout();
}"""
    if old_animate in text:
        text = text.replace(old_animate, new_animate, 1)
    elif "const int totalTicks = std::max(1, mAnimation.tTicks);" not in text:
        print("[WARN] ofxModalWindow.cpp animate() block did not match", file=sys.stderr)

    # Idempotent upgrade for previously-patched ofxModalWindow.cpp files missing priority or mVisible = false
    text = re.sub(
        r'ofRemoveListener\((ofEvents\(\)\.\w+,\s*\w+,\s*&ofxModalWindow::\w+)\);',
        r'ofRemoveListener(\1, OF_EVENT_ORDER_AFTER_APP + 9999);',
        text
    )
    text = text.replace(
        "        }   else if (mState == FADING_OUT){\n            mState = HIDDEN;\n        // modal is closed",
        "        }   else if (mState == FADING_OUT){\n            mState = HIDDEN;\n            mVisible = false;\n        // modal is closed"
    )

    if text != norm:
        with open(modal_cpp, "w", encoding="utf-8") as f:
            f.write(text.replace("\n", newline))
        print("[OK] patched ofxModal/src/ofxModalWindow.cpp (animation ticks & lifecycle)")
PYEOF

echo "==> Addon patches applied."
