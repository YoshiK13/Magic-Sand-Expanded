/***********************************************************************
ofApp.cpp - main openframeworks app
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

#include "ofApp.h"
#include <algorithm>
#include <cmath>

void ofApp::setup() {
	// OF basics
	ofSetFrameRate(60);
	ofBackground(0);
	ofSetVerticalSync(true);
	ofSetLogLevel(OF_LOG_NOTICE);
	ofSetLogLevel("ofThread", OF_LOG_WARNING);
	ofSetLogLevel("ofFbo", OF_LOG_ERROR);
	ofSetLogLevel("ofShader", OF_LOG_ERROR);
	ofSetLogLevel("ofxKinect", OF_LOG_WARNING);

	// Setup kinectProjector
	kinectProjector = std::make_shared<KinectProjector>(projWindow);
	kinectProjector->setup(true);
	
	// Setup sandSurfaceRenderer
	sandSurfaceRenderer = std::make_unique<SandSurfaceRenderer>(kinectProjector, projWindow);
	sandSurfaceRenderer->setup(true);
	
	// Retrieve variables
	ofVec2f kinectRes = kinectProjector->getKinectRes();
	ofVec2f projRes = projWindow
		? ofVec2f(std::max(1, projWindow->getWidth()), std::max(1, projWindow->getHeight()))
		: ofVec2f(800.0f, 600.0f);
	initialProjRes = projRes;
	ofRectangle kinectROI = kinectProjector->getKinectROI();
	////mainWindowROI = ofRectangle(600, 30, 600, 450);
	//mainWindowROI = ofRectangle(0, 0, 640, 480);
	mainWindowROI = ofRectangle((ofGetWindowWidth()-kinectRes.x)/2, (ofGetWindowHeight()-kinectRes.y)/2, kinectRes.x, kinectRes.y);

	mapGameController.setup(kinectProjector);
	mapGameController.setProjectorRes(projRes);
	mapGameController.setKinectRes(kinectRes);
	mapGameController.setKinectROI(kinectROI);

	boidGameController.setup(kinectProjector);
	boidGameController.setProjectorRes(projRes);
	boidGameController.setKinectRes(kinectRes);
	boidGameController.setKinectROI(kinectROI);

}


void ofApp::update() {
    // Call kinectProjector->update() first during the update function()
	kinectProjector->update();
	const bool isRunning = (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING);
	const bool modalOpen = ofxModal::visible();
	sandSurfaceRenderer->setActive(isRunning);
	sandSurfaceRenderer->setGuiInteractive(isRunning && !modalOpen);
   	sandSurfaceRenderer->update();
    
	if (kinectProjector->getKinectROI() != mapGameController.getKinectROI())
	{
		ofRectangle kinectROI = kinectProjector->getKinectROI();
		mapGameController.setKinectROI(kinectROI);
		boidGameController.setKinectROI(kinectROI);
	}

	if (isRunning) {
		mapGameController.update();
		boidGameController.setGuiInteractive(
			mapGameController.isIdle() &&
			boidGameController.isTimedGameIdle() &&
			!modalOpen);
		boidGameController.update();
	} else {
		boidGameController.setGuiInteractive(false);
	}

	// Ensure FBO writes in mainWindow context are visible before secondWindow reads shared textures
	if (ofIsGLProgrammableRenderer()) {
		if (fboSyncFence != nullptr) {
			glDeleteSync(fboSyncFence);
			fboSyncFence = nullptr;
		}
		fboSyncFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
		glFlush();
	} else {
		glFinish();
	}
}


void ofApp::draw() 
{
	float x = mainWindowROI.x;
	float y = mainWindowROI.y;
	float w = mainWindowROI.width;
	float h = mainWindowROI.height;

	if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING)
	{
		sandSurfaceRenderer->drawMainWindow(x, y, w, h);//400, 20, 400, 300);
		boidGameController.drawMainWindow(x, y, w, h);
		mapGameController.drawMainWindow(x, y, w, h);
	}

	kinectProjector->drawMainWindow(x, y, w, h);
}

void ofApp::drawProjWindow(ofEventArgs &args) 
{
	if (fboSyncFence != nullptr) {
		glWaitSync(fboSyncFence, 0, GL_TIMEOUT_IGNORED);
		glDeleteSync(fboSyncFence);
		fboSyncFence = nullptr;
	}
	bool scaled = false;
	if (projWindow && initialProjRes.x > 0.0f && initialProjRes.y > 0.0f) {
		const int pw = projWindow->getWidth();
		const int ph = projWindow->getHeight();
		if (pw > 0 && ph > 0 && (pw != static_cast<int>(initialProjRes.x) || ph != static_cast<int>(initialProjRes.y))) {
			ofPushMatrix();
			ofScale(static_cast<float>(pw) / initialProjRes.x, static_cast<float>(ph) / initialProjRes.y);
			scaled = true;
		}
	}
	ofSetColor(255, 255, 255);
	if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING)
	{
		sandSurfaceRenderer->drawProjectorWindow();
		mapGameController.drawProjectorWindow();
		boidGameController.drawProjectorWindow();
	}
	kinectProjector->drawProjectorWindow();
	if (scaled) {
		ofPopMatrix();
	}
}

void ofApp::onProjKeyPressed(ofKeyEventArgs& args)
{
	if (args.key == OF_KEY_F11 && !ofxModal::visible() && projWindow) {
		projWindow->toggleFullscreen();
	}
}

void ofApp::keyPressed(int key) 
{
	if (ofxModal::visible())
	{
		return;
	}
	if (key == OF_KEY_F11)
	{
		if (projWindow)
		{
			projWindow->toggleFullscreen();
		}
	}
	else if (key == 'c')
	{
		kinectProjector->SaveKinectColorImage();
	}
	else if (key == 'd')
	{
		kinectProjector->SaveFilteredDepthImage();
	}
	else if (key == ' ')
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING && 
			boidGameController.isIdle()) // do not start map game if boidgame is not idle
		{
			if (mapGameController.isIdle())
			{
				mapGameController.setDebug(kinectProjector->getDumpDebugFiles());
				mapGameController.StartGame();
			}
			else
			{
				mapGameController.ButtonPressed();
			}
		}
		else if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_SETUP)
		{
			// Try to start the application
			kinectProjector->startApplication();
		}
	}
	else if (key == 'f' || key == 'r')
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING)
		{
			if (mapGameController.isIdle())
			{
				boidGameController.setDebug(kinectProjector->getDumpDebugFiles());
				boidGameController.StartGame(2);
			}
			else 
			{
				mapGameController.EndButtonPressed();
			}
		}
	}
	else if (key == '1') // Absolute beginner
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING && mapGameController.isIdle())
		{
			boidGameController.setDebug(kinectProjector->getDumpDebugFiles());
			boidGameController.StartGame(0);
		}
	}
	else if (key == '2') 
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING && mapGameController.isIdle())
		{
			boidGameController.setDebug(kinectProjector->getDumpDebugFiles());
			boidGameController.StartGame(1);
		}
	}
	else if (key == '3')
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING && mapGameController.isIdle())
		{
			boidGameController.setDebug(kinectProjector->getDumpDebugFiles());
			boidGameController.StartGame(2);
		}
	}
	else if (key == '4')
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING && mapGameController.isIdle())
		{
			boidGameController.setDebug(kinectProjector->getDumpDebugFiles());
			boidGameController.StartGame(3);
		}
	}
	else if (key == 'm')
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING && mapGameController.isIdle())
		{
			boidGameController.setDebug(kinectProjector->getDumpDebugFiles());
			boidGameController.StartSeekMotherGame();
		}
	}
	else if (key == 't')
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING &&
			boidGameController.isIdle() && mapGameController.isIdle())
		{
			mapGameController.setDebug(kinectProjector->getDumpDebugFiles());
			mapGameController.RealTimeTestMe();
		}
	}
	else if (key == 'w')
	{
		if (kinectProjector->GetApplicationState() == KinectProjector::APPLICATION_STATE_RUNNING &&
			boidGameController.isIdle() && mapGameController.isIdle())
		{
			mapGameController.setDebug(kinectProjector->getDumpDebugFiles());
			mapGameController.DebugTestMe();
		}
	}
}

void ofApp::keyReleased(int key) {

}

void ofApp::mouseMoved(int x, int y) {

}

void ofApp::mouseDragged(int x, int y, int button) {
	if (ofxModal::visible()) {
		return;
	}
	const ofVec2f kinectRes = kinectProjector->getKinectRes();
	const float sx = (mainWindowROI.width > 0.0f) ? (kinectRes.x / mainWindowROI.width) : 1.0f;
	const float sy = (mainWindowROI.height > 0.0f) ? (kinectRes.y / mainWindowROI.height) : 1.0f;
	// We assume that we only use this during ROI annotation
	kinectProjector->mouseDragged(
		static_cast<int>(std::lround((x - mainWindowROI.x) * sx)),
		static_cast<int>(std::lround((y - mainWindowROI.y) * sy)),
		button);
}

void ofApp::mousePressed(int x, int y, int button) 
{
	if (ofxModal::visible() || (kinectProjector && kinectProjector->isMouseOverGui(x, y)))
	{
		return;
	}
	if (mainWindowROI.inside((float)x, (float)y))
	{
		const ofVec2f kinectRes = kinectProjector->getKinectRes();
		const float sx = (mainWindowROI.width > 0.0f) ? (kinectRes.x / mainWindowROI.width) : 1.0f;
		const float sy = (mainWindowROI.height > 0.0f) ? (kinectRes.y / mainWindowROI.height) : 1.0f;
		kinectProjector->mousePressed(
			static_cast<int>(std::lround((x - mainWindowROI.x) * sx)),
			static_cast<int>(std::lround((y - mainWindowROI.y) * sy)),
			button);
	}
}

void ofApp::mouseReleased(int x, int y, int button) {
	if (ofxModal::visible()) {
		return;
	}
	const ofVec2f kinectRes = kinectProjector->getKinectRes();
	const float sx = (mainWindowROI.width > 0.0f) ? (kinectRes.x / mainWindowROI.width) : 1.0f;
	const float sy = (mainWindowROI.height > 0.0f) ? (kinectRes.y / mainWindowROI.height) : 1.0f;
	// We assume that we only use this during ROI annotation
	kinectProjector->mouseReleased(
		static_cast<int>(std::lround((x - mainWindowROI.x) * sx)),
		static_cast<int>(std::lround((y - mainWindowROI.y) * sy)),
		button);

}

void ofApp::mouseEntered(int x, int y) {

}

void ofApp::mouseExited(int x, int y) {

}

void ofApp::windowResized(int w, int h) {
	if (kinectProjector) {
		ofVec2f kinectRes = kinectProjector->getKinectRes();
		if (kinectRes.x > 0.0f && kinectRes.y > 0.0f && w > 0 && h > 0) {
			const float scale = std::min(1.0f, std::min(static_cast<float>(w) / kinectRes.x, static_cast<float>(h) / kinectRes.y));
			const float roiW = kinectRes.x * scale;
			const float roiH = kinectRes.y * scale;
			mainWindowROI = ofRectangle(
				std::max(0.0f, (static_cast<float>(w) - roiW) / 2.0f),
				std::max(0.0f, (static_cast<float>(h) - roiH) / 2.0f),
				roiW,
				roiH
			);
		}
	}
}

void ofApp::gotMessage(ofMessage msg) {

}

void ofApp::dragEvent(ofDragInfo dragInfo) {

}

void ofApp::exit() {
	if (projWindow) {
		ofRemoveListener(projWindow->events().draw, this, &ofApp::drawProjWindow);
		ofRemoveListener(projWindow->events().keyPressed, this, &ofApp::onProjKeyPressed);
		projWindow->setWindowShouldClose();
		projWindow.reset();
	}
	if (fboSyncFence != nullptr) {
		glDeleteSync(fboSyncFence);
		fboSyncFence = nullptr;
	}
}

