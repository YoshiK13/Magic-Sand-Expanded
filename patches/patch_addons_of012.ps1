param(
    [string]$AddonsDir = $(if ($env:OF_ROOT) { Join-Path $env:OF_ROOT "addons" } else { "" })
)

$ErrorActionPreference = "Stop"

if (-not $AddonsDir -or -not (Test-Path $AddonsDir)) {
    Write-Error "Addons directory not found: '$AddonsDir'. Pass -AddonsDir C:\path\to\of\addons or set `$env:OF_ROOT."
    exit 1
}

Write-Host "==> Patching addons in: $AddonsDir"

# 1. ofxKinect: open FREENECT_DEVICE_CAMERA only (fixes K4W Model 1473)
$kinectCpp = Join-Path $AddonsDir "ofxKinect\src\ofxKinect.cpp"
if (Test-Path $kinectCpp) {
    $content = Get-Content $kinectCpp -Raw
    $updated = $content.Replace("FREENECT_DEVICE_MOTOR | FREENECT_DEVICE_CAMERA", "FREENECT_DEVICE_CAMERA")
    if ($updated -ne $content) {
        Set-Content -Path $kinectCpp -Value $updated -NoNewline
        Write-Host "[OK] ofxKinect patched (FREENECT_DEVICE_CAMERA)"
    }
}

# 2. ofxCv: C++20 forbids template-id on constructor declaration Tracker<T>()
$trackerH = Join-Path $AddonsDir "ofxCv\libs\ofxCv\include\ofxCv\Tracker.h"
if (Test-Path $trackerH) {
    $content = Get-Content $trackerH -Raw
    $updated = $content.Replace("Tracker<T>()", "Tracker()")
    if ($updated -ne $content) {
        Set-Content -Path $trackerH -Value $updated -NoNewline
        Write-Host "[OK] ofxCv Tracker.h patched (Tracker())"
    }
}

# 3. ofxDatGui, ofxModal, ofxParagraph: C++17/C++20 std:: qualifications and headers
foreach ($addon in @("ofxDatGui", "ofxModal", "ofxParagraph")) {
    $srcDir = Join-Path $AddonsDir "$addon\src"
    if (-not (Test-Path $srcDir)) { continue }
    Get-ChildItem -Path $srcDir -Recurse -Include *.h,*.hpp,*.cpp | ForEach-Object {
        $orig = Get-Content $_.FullName -Raw
        $text = $orig

        if ($text -match '(?<!std::)\b(unique_ptr|make_unique)\s*<') {
            $text = [regex]::Replace($text, '(?<!std::)\b(unique_ptr|make_unique)\s*<', 'std::$1<')
            if (($_.Extension -in ".h",".hpp") -and ($text -notmatch '#include <memory>')) {
                $text = "#include <memory>`r`n" + $text
            }
        }

        if ($text -match '(?<!std::)\bsetprecision\s*\(') {
            $text = [regex]::Replace($text, '(?<!std::)\bsetprecision\s*\(', 'std::setprecision(')
            if ($text -notmatch '#include <iomanip>') {
                $text = "#include <iomanip>`r`n" + $text
            }
        }

        if ($_.Name -eq "ofxDatGuiTextInputField.h") {
            $text = [regex]::Replace($text, '(?<!std::)\b(min|max)\(', 'std::$1(')
            if ($text -notmatch '#include <algorithm>') {
                $text = "#include <algorithm>`r`n" + $text
            }
        }

        if ($text -ne $orig) {
            Set-Content -Path $_.FullName -Value $text -NoNewline
            Write-Host "[OK] patched $($_.FullName.Substring($AddonsDir.Length + 1))"
        }
    }
}

# 4. ofxModal: Fix OF 0.12.1 animation tick calculation when ofGetFrameRate() == 0 during setup(),
# prevent division-by-zero / INT_MIN off-screen modals, clean up windowResized listener,
# and allow immediate show() while an older modal is fading out.
$modalCpp = Join-Path $AddonsDir "ofxModal\src\ofxModalWindow.cpp"
if (Test-Path $modalCpp) {
    $origModal = Get-Content $modalCpp -Raw
    $newline = if ($origModal.Contains("`r`n")) { "`r`n" } else { "`n" }
    $norm = $origModal.Replace("`r`n", "`n")
    $text = $norm

    if (-not $text.Contains("#include <algorithm>")) {
        $text = $text.Replace('#include "ofxModalWindow.h"', "#include `"ofxModalWindow.h`"`n#include <algorithm>`n#include <cmath>")
    }

    $oldCtor = @"
    mCancelable = true;
    mCloseButton.mouseOver = false;
"@.Replace("`r`n", "`n")
    $newCtor = @"
    mVisible = false;
    mState = HIDDEN;
    mAnimation.nTicks = 0;
    mAnimation.tTicks = 6;
    mAnimation.percent = 0.0f;
    mAnimation.nOpacity = 0.0f;
    mAnimation.tOpacity = 0.7f;
    mCancelable = true;
    mCloseButton.mouseOver = false;
"@.Replace("`r`n", "`n")
    if (-not $text.Contains("mAnimation.tTicks = 6;") -and $text.Contains($oldCtor)) {
        $text = $text.Replace($oldCtor, $newCtor)
    }

    $oldSetTheme = "    mAnimation.tTicks = theme->animation.speed * ofGetFrameRate();"
    $newSetTheme = @"
    float modalFps = ofGetFrameRate();
    if (modalFps <= 1.0f) {
        modalFps = ofGetTargetFrameRate();
    }
    if (modalFps <= 1.0f) {
        modalFps = 60.0f;
    }
    mAnimation.tTicks = std::max(1, static_cast<int>(std::round(theme->animation.speed * modalFps)));
"@.Replace("`r`n", "`n")
    if (-not $text.Contains("modalFps = ofGetTargetFrameRate();") -and $text.Contains($oldSetTheme)) {
        $text = $text.Replace($oldSetTheme, $newSetTheme)
    }

    $oldShow = @"
void ofxModalWindow::show()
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
}
"@.Replace("`r`n", "`n")
    $newShow = @"
void ofxModalWindow::show()
{
    if (activeModal != nullptr && activeModal->mState == FADING_OUT){
        ofxModalWindow* closing = activeModal;
        closing->mState = HIDDEN;
        closing->mVisible = false;
        activeModal = nullptr;
        ofRemoveListener(ofEvents().draw, closing, &ofxModalWindow::onDraw);
        ofRemoveListener(ofEvents().update, closing, &ofxModalWindow::onUpdate);
        ofRemoveListener(ofEvents().mouseMoved, closing, &ofxModalWindow::onMouseMove);
        ofRemoveListener(ofEvents().mousePressed, closing, &ofxModalWindow::onMousePress);
        ofRemoveListener(ofEvents().windowResized, closing, &ofxModalWindow::onWindowResize);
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
}
"@.Replace("`r`n", "`n")
    if ($text.Contains($oldShow)) {
        $text = $text.Replace($oldShow, $newShow)
    }

    $oldAnimate = @"
void ofxModalWindow::animate()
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
}
"@.Replace("`r`n", "`n")
    $newAnimate = @"
void ofxModalWindow::animate()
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
        // modal is closed, ok to show another one now //
            activeModal = nullptr;
            ofRemoveListener(ofEvents().draw, this, &ofxModalWindow::onDraw);
            ofRemoveListener(ofEvents().update, this, &ofxModalWindow::onUpdate);
            ofRemoveListener(ofEvents().mouseMoved, this, &ofxModalWindow::onMouseMove);
            ofRemoveListener(ofEvents().mousePressed, this, &ofxModalWindow::onMousePress);
            ofRemoveListener(ofEvents().windowResized, this, &ofxModalWindow::onWindowResize);
            dispatchCallbacks(ofxModalEvent::HIDDEN);
        }
    }
// sync modal components as window moves //
    layout();
}
"@.Replace("`r`n", "`n")
    if ($text.Contains($oldAnimate)) {
        $text = $text.Replace($oldAnimate, $newAnimate)
    }

    if ($text -ne $norm) {
        Set-Content -Path $modalCpp -Value $text.Replace("`n", $newline) -NoNewline
        Write-Host "[OK] patched ofxModal\src\ofxModalWindow.cpp (animation ticks & lifecycle)"
    }
}

Write-Host "==> Addon patches applied."
