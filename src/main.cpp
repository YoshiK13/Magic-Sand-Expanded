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

const std::string MagicSandVersion = "1.5.4.2";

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
			settings.width = 1600;
			settings.height = 800;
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
			settings.width = winW;
			settings.height = winH;
			settings.setPosition(ofVec2f(
				xM + (desktopMode->width - winW) / 2,
				yM + (desktopMode->height - winH) / 2
			));
		}
		else
		{
			// Projector window full screen
			settings.width = std::max(1, desktopMode->width);
			settings.height = std::max(1, desktopMode->height);
			settings.setPosition(ofVec2f(xM, yM));
		}

		return true;
	}
	else {
		settings.width = 1600; // Default settings
		settings.height = 800;
		settings.setPosition(ofVec2f(0, 0));
		return false;
	}

}

//========================================================================
int main() {
	const char* envDataPath = getenv("OF_DATA_PATH");
	if (envDataPath && envDataPath[0] != '\0') {
		if (!ofDirectory::doesDirectoryExist(envDataPath, false)) {
			ofDirectory::createDirectory(envDataPath, false, true);
		}
		if (ofDirectory::doesDirectoryExist(envDataPath, false)) {
			string p = ofFilePath::addTrailingSlash(envDataPath);
			ofSetDataPathRoot(p);
			cout << "[Magic-Sand] OF_DATA_PATH successfully configured: " << p << endl;
		} else {
			cerr << "[Magic-Sand] Warning: OF_DATA_PATH is not an accessible directory: " << envDataPath << endl;
		}
	}

	ofGLFWWindowSettings settings;
//	setFirstWindowDimensions(settings);
	//settings.width = 1200;
 //	settings.height = 600;
    settings.width = 1600; // Default settings
    settings.height = 800;
    settings.setPosition(ofVec2f(0, 0));
	settings.resizable = true;
	settings.decorated = true;
	settings.title = "Magic-Sand " + MagicSandVersion;
	shared_ptr<ofAppBaseWindow> mainWindow = ofCreateWindow(settings);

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
    mainWindow->setWindowShape(settings.width, settings.height);
    
	setWindowDimensions(settings, 1);
	settings.resizable = false;
	settings.decorated = false;
	settings.shareContextWith = mainWindow;
	shared_ptr<ofAppBaseWindow> secondWindow = ofCreateWindow(settings);
	secondWindow->setWindowPosition(settings.getPosition().x, settings.getPosition().y);
	secondWindow->setWindowShape(settings.width, settings.height);
	secondWindow->setVerticalSync(false);

	shared_ptr<ofApp> mainApp(new ofApp);
	ofAddListener(secondWindow->events().draw, mainApp.get(), &ofApp::drawProjWindow);
	mainApp->projWindow = secondWindow;
		
	ofRunApp(mainWindow, mainApp);
	ofRunMainLoop();
}
