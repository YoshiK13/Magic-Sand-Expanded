/***********************************************************************
Main.cpp
Copyright (c) 2016-2017 Thomas Wolf and Rasmus R. Paulsen (people.compute.dtu.dk/rapa)

This file is part of the Magic Sand.

The Magic Sand is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The Magic Sand is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License along
with the Augmented Reality Sandbox; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/


#include "ofMain.h"
#include "ofApp.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

static bool canCreateGL32Core() {
	if (!glfwInit()) {
		return false;
	}
	glfwDefaultWindowHints();
	glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
	GLFWwindow* probe = glfwCreateWindow(1, 1, "", nullptr, nullptr);
	const bool ok = (probe != nullptr);
	if (probe) {
		glfwDestroyWindow(probe);
	}
	glfwDefaultWindowHints();
	return ok;
}

const std::string MagicSandVersion = "2.0.0";

bool setWindowDimensions(ofGLFWWindowSettings& settings, int windowsNum) {
	int count;
	GLFWmonitor** monitors = glfwGetMonitors(&count);
	cout << "Number of screens found: " << count << endl;
	if (count > windowsNum && monitors != nullptr && monitors[windowsNum] != nullptr) {
		int xM = 0; int yM = 0;
		glfwGetMonitorPos(monitors[windowsNum], &xM, &yM);
		const GLFWvidmode * desktopMode = glfwGetVideoMode(monitors[windowsNum]);
		if (desktopMode == nullptr || desktopMode->width <= 0 || desktopMode->height <= 0) {
			cout << "Monitor " << windowsNum << " video mode unavailable, using fallback 1600x800" << endl;
			settings.setSize(1600, 800);
			settings.setPosition(ofVec2f(xM, yM));
			return false;
		}

        cout << "Monitor " << windowsNum << " size: " << desktopMode->width << "x" << desktopMode->height
             << " at (" << xM << ", " << yM << ")" << endl;
		
		if (windowsNum == 0)
		{
			// Make main window almost full screen - centered on monitor 0 even across multi-monitor/TwinView desktops
			const int winW = std::max(1, (int)(desktopMode->width * 4.0 / 5.0));
			const int winH = std::max(1, (int)(desktopMode->height * 4.0 / 5.0));
			settings.setSize(winW, winH);
			settings.setPosition(ofVec2f(
				xM + (desktopMode->width - winW) / 2,
				yM + (desktopMode->height - winH) / 2
			));
		}
		else
		{
			// Projector window full screen
			settings.setSize(
				std::max(1, desktopMode->width),
				std::max(1, desktopMode->height)
			);
			settings.setPosition(ofVec2f(xM, yM));
		}

		return true;
	}
	else {
		settings.setSize(1600, 800); // Default settings
		settings.setPosition(ofVec2f(0, 0));
		return false;
	}

}

//========================================================================
int main(int argc, char* argv[]) {
	bool useLegacyGL2 = false;
	const char* envGlLegacy = getenv("MAGIC_SAND_GL_LEGACY");
	if (envGlLegacy && strcmp(envGlLegacy, "1") == 0) {
		useLegacyGL2 = true;
	}
	for (int i = 1; i < argc; ++i) {
		if (strcmp(argv[i], "--gl2") == 0) {
			useLegacyGL2 = true;
		}
	}

	const char* envDataPath = getenv("OF_DATA_PATH");
	if (envDataPath && envDataPath[0] != '\0') {
		if (!ofDirectory::doesDirectoryExist(envDataPath, false)) {
			ofDirectory::createDirectory(envDataPath, false, true);
		}
		if (ofDirectory::doesDirectoryExist(envDataPath, false)) {
			std::string p = ofFilePath::addTrailingSlash(envDataPath);
			ofSetDataPathRoot(p);
			std::cout << "[Magic-Sand] OF_DATA_PATH successfully configured: " << p << std::endl;
		} else {
			std::cerr << "[Magic-Sand] Warning: OF_DATA_PATH is not an accessible directory: " << envDataPath << std::endl;
		}
	} else {
		std::error_code ec;
		std::filesystem::path defaultData(ofToDataPath("", true));
		bool defaultWritable = false;
		if (!defaultData.empty() && std::filesystem::exists(defaultData, ec)) {
			std::filesystem::path probe = defaultData / ".ms_write_test";
			{
				std::ofstream probeOut(probe);
				if (probeOut.is_open()) {
					defaultWritable = true;
				}
			}
			if (defaultWritable) {
				std::filesystem::remove(probe, ec);
			}
		}
		if (!defaultWritable) {
			std::filesystem::path userDataDir;
#ifdef _WIN32
			const char* appData = getenv("APPDATA");
			if (!appData || appData[0] == '\0') {
				appData = getenv("LOCALAPPDATA");
			}
			if (appData && appData[0] != '\0') {
				userDataDir = std::filesystem::path(appData) / "Magic-Sand" / "data";
			}
#elif defined(__APPLE__)
			const char* home = getenv("HOME");
			if (home && home[0] != '\0') {
				userDataDir = std::filesystem::path(home) / "Library" / "Application Support" / "Magic-Sand" / "data";
			}
#elif defined(__linux__)
			const char* xdgData = getenv("XDG_DATA_HOME");
			if (xdgData && xdgData[0] != '\0') {
				userDataDir = std::filesystem::path(xdgData) / "Magic-Sand" / "data";
			} else {
				const char* home = getenv("HOME");
				if (home && home[0] != '\0') {
					userDataDir = std::filesystem::path(home) / ".local" / "share" / "Magic-Sand" / "data";
				}
			}
#endif
			if (!userDataDir.empty()) {
				std::filesystem::create_directories(userDataDir, ec);
				if (!ec && std::filesystem::exists(defaultData, ec)) {
					// Force-refresh immutable engine assets (shaders, GUI theme, fonts) on upgrade
					for (const char* assetDir : {"shaders", "ofxbraitsch"}) {
						std::filesystem::path srcAsset = defaultData / assetDir;
						if (std::filesystem::exists(srcAsset, ec)) {
							std::filesystem::copy(
								srcAsset,
								userDataDir / assetDir,
								std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
								ec
							);
							if (ec) {
								std::cerr << "[Magic-Sand] Warning: failed to copy asset dir " << assetDir << ": " << ec.message() << std::endl;
								ec.clear();
							}
						}
					}
					for (const auto& entry : std::filesystem::directory_iterator(defaultData, ec)) {
						if (entry.is_regular_file(ec) && entry.path().extension() == ".ttf") {
							std::filesystem::copy_file(
								entry.path(),
								userDataDir / entry.path().filename(),
								std::filesystem::copy_options::overwrite_existing,
								ec
							);
							if (ec) {
								std::cerr << "[Magic-Sand] Warning: failed to copy font " << entry.path().filename().string() << ": " << ec.message() << std::endl;
								ec.clear();
							}
						}
					}
					std::filesystem::copy(
						defaultData,
						userDataDir,
						std::filesystem::copy_options::recursive | std::filesystem::copy_options::skip_existing,
						ec
					);
					if (ec) {
						std::cerr << "[Magic-Sand] Warning: failed to copy user data defaults: " << ec.message() << std::endl;
						ec.clear();
					}
				}
				if (std::filesystem::exists(userDataDir, ec)) {
					// Ensure copied defaults are owner-writable so settings/colormaps can always be saved
					std::filesystem::permissions(
						userDataDir,
						std::filesystem::perms::owner_write,
						std::filesystem::perm_options::add,
						ec
					);
					ec.clear();
					for (auto it = std::filesystem::recursive_directory_iterator(userDataDir, ec);
					     !ec && it != std::filesystem::recursive_directory_iterator();
					     it.increment(ec)) {
						std::error_code permEc;
						std::filesystem::permissions(
							it->path(),
							std::filesystem::perms::owner_write,
							std::filesystem::perm_options::add,
							permEc
						);
					}
					ec.clear();
					std::string p = ofFilePath::addTrailingSlash(userDataDir.string());
					ofSetDataPathRoot(p);
					std::cout << "[Magic-Sand] Redirected mutable data directory to: " << p << std::endl;
				}
			}
		}
	}

	if (!useLegacyGL2 && !canCreateGL32Core()) {
		ofLogWarning("MagicSand") << "OpenGL 3.2 Core context probe failed; falling back to OpenGL 2.1 (--gl2)";
		useLegacyGL2 = true;
	}

	ofGLFWWindowSettings settings;
	if (useLegacyGL2) {
		settings.setGLVersion(2, 1);
		ofLogNotice("MagicSand") << "Requesting OpenGL 2.1 compatibility renderer (--gl2)";
	} else {
		settings.setGLVersion(3, 2);
		ofLogNotice("MagicSand") << "Requesting OpenGL 3.2 Core programmable renderer";
	}
	settings.setSize(1600, 800);
	settings.setPosition(ofVec2f(0, 0));
	settings.resizable = true;
	settings.decorated = true;
	settings.title = "Magic-Sand " + MagicSandVersion;
	shared_ptr<ofAppBaseWindow> mainWindow = ofCreateWindow(settings);
	if (!mainWindow || mainWindow->getWindowContext() == nullptr) {
		ofLogError("MagicSand") << "Failed to create main application window.";
		return 1;
	}

	const char* glVendor   = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
	const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
	const char* glVersion  = reinterpret_cast<const char*>(glGetString(GL_VERSION));
	const char* glslVer    = reinterpret_cast<const char*>(glGetString(GL_SHADING_LANGUAGE_VERSION));
	ofLogNotice("MagicSand") << "OpenGL Vendor: " << (glVendor ? glVendor : "unknown");
	ofLogNotice("MagicSand") << "OpenGL Renderer: " << (glRenderer ? glRenderer : "unknown");
	ofLogNotice("MagicSand") << "OpenGL Version: " << (glVersion ? glVersion : "unknown")
	                         << " | GLSL: " << (glslVer ? glslVer : "unknown")
	                         << " | ProgrammableRenderer: " << (ofIsGLProgrammableRenderer() ? "yes" : "no");
    
	setWindowDimensions(settings, 0);
	mainWindow->setWindowPosition(settings.getPosition().x, settings.getPosition().y);
	mainWindow->setWindowShape(settings.getWidth(), settings.getHeight());
    
	if (!setWindowDimensions(settings, 1)) {
		// Keep projector window borderless even on single-monitor setups so an OS titlebar
		// never steals projection area or skews calibration coordinates; use F11 to toggle fullscreen.
		settings.setSize(800, 600);
		settings.setPosition(ofVec2f(40, 40));
	}
	settings.resizable = false;
	settings.decorated = false;
	settings.shareContextWith = mainWindow;
	shared_ptr<ofAppBaseWindow> secondWindow = ofCreateWindow(settings);
	if (secondWindow) {
		secondWindow->setWindowPosition(settings.getPosition().x, settings.getPosition().y);
		secondWindow->setWindowShape(settings.getWidth(), settings.getHeight());
		secondWindow->setVerticalSync(false);
	}

	shared_ptr<ofApp> mainApp(new ofApp);
	if (secondWindow) {
		ofAddListener(secondWindow->events().draw, mainApp.get(), &ofApp::drawProjWindow);
		ofAddListener(secondWindow->events().keyPressed, mainApp.get(), &ofApp::onProjKeyPressed);
		mainApp->projWindow = secondWindow;
	}
		
	ofRunApp(mainWindow, mainApp);
	ofRunMainLoop();
}
