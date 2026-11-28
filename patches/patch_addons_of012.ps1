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
        Write-Host "  [ok] ofxKinect patched (FREENECT_DEVICE_CAMERA)"
    }
}

# 2. ofxCv: C++20 forbids template-id on constructor declaration Tracker<T>()
$trackerH = Join-Path $AddonsDir "ofxCv\libs\ofxCv\include\ofxCv\Tracker.h"
if (Test-Path $trackerH) {
    $content = Get-Content $trackerH -Raw
    $updated = $content.Replace("Tracker<T>()", "Tracker()")
    if ($updated -ne $content) {
        Set-Content -Path $trackerH -Value $updated -NoNewline
        Write-Host "  [ok] ofxCv Tracker.h patched (Tracker())"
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
            Write-Host "  [ok] patched $($_.FullName.Substring($AddonsDir.Length + 1))"
        }
    }
}

Write-Host "==> Addon patches applied."
