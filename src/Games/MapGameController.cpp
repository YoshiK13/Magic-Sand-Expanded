/***********************************************************************
MapGameController.cpp - Controller for a Sandbox mapping / Island game
Copyright (c) 2017  Rasmus R. Paulsen (people.compute.dtu.dk/rapa)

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


#include "MapGameController.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <string>
//#include <direct.h>

namespace {
std::string formatMapDateTimeString()
{
	const time_t t = time(0);
	const std::tm now = ofxCSG::localTimeSafe(t);
	std::stringstream ss;
	ss << std::setfill('0')
		<< std::setw(2) << now.tm_mday << '-'
		<< std::setw(2) << (now.tm_mon + 1) << '-'
		<< (now.tm_year + 1900) << '-'
		<< std::setw(2) << now.tm_hour << '-'
		<< std::setw(2) << now.tm_min << '-'
		<< std::setw(2) << now.tm_sec;
	return ss.str();
}

void drawFittedMapString(const ofTrueTypeFont& font, const std::string& text, float centerX, float baselineY, float maxWidth)
{
	if (!font.isLoaded() || text.empty()) return;
	const float w = font.stringWidth(text);
	const float scale = (maxWidth > 1.0f && w > maxWidth) ? (maxWidth / w) : 1.0f;
	ofPushMatrix();
	ofTranslate(centerX, baselineY);
	if (scale < 1.0f) {
		ofScale(scale, scale);
	}
	font.drawString(text, -w * 0.5f, 0.0f);
	ofPopMatrix();
}

void drawFittedMapStringLeft(const ofTrueTypeFont& font, const std::string& text, float leftX, float baselineY, float maxWidth)
{
	if (!font.isLoaded() || text.empty()) return;
	const float w = font.stringWidth(text);
	const float scale = (maxWidth > 1.0f && w > maxWidth) ? (maxWidth / w) : 1.0f;
	ofPushMatrix();
	ofTranslate(leftX, baselineY);
	if (scale < 1.0f) {
		ofScale(scale, scale);
	}
	font.drawString(text, 0.0f, 0.0f);
	ofPopMatrix();
}
}

CMapGameController::CMapGameController()
{
	DataBaseDir = "mapGame/";
	setDebug(false);

	MinSearchAngle = 180 - 45;
	MaxSearchAngle = 180 + 45;

	ROI = cv::Rect(0, 0, 640, 480);
	lastSafeROI = ROI;
	Score = 0.0;
	ShowScore = false;
	islandNameRevealed = false;
	pendingStopAfterWarning = false;
	pendingRetryCountdown = false;
	lastCountdownDisplayed = -1;
	ButtonPressTime = -1;

	CheckedForIsland = 0;
	LastTimeEvent = ofGetElapsedTimef();
	doShowMatchResultContourLines = true;
	SetupGameSequence();
}

CMapGameController::~CMapGameController()
{
}

void CMapGameController::setup(std::shared_ptr<KinectProjector> const& k)
{
	kinectProjector = k;

	ofTrueTypeFont::setGlobalDpi(72);
	if (!scoreFont.load("verdana.ttf", 64))
		std::cout << "Could not read font verdana.ttf" << std::endl;
	if (!nameFont.load("verdana.ttf", 128))
		std::cout << "Could not read font verdana.ttf" << std::endl;

	//if (!nameFont.loadFont("cooperBlack.ttf", 64))
	//	std::cout << "Could not read font cooperBlack.ttf" << std::endl;

	std::string SplashScreenFname = DataBaseDir + "art/IslandGameSplashScreen.png";
	if (!splashScreen.load(SplashScreenFname))
	{
		ofLogVerbose("CMapGameController") << "could not read splash screen: " << SplashScreenFname;
	}

	referenceMapHandler.Init();
	referenceMapHandler.SetCycleMode(2);
	int nRefMaps = referenceMapHandler.ReferenceMaps.size();
	scoreTrackers.resize(nRefMaps);
	scoreFileNames.resize(nRefMaps);

	for (int i = 0; i < nRefMaps; i++)
	{
		std::string tfname = DataBaseDir + "Scores/" + referenceMapHandler.ReferenceMaps[i] + "_scores.xml";
		scoreFileNames[i] = tfname;

		scoreTrackers[i].LoadScoresXML(scoreFileNames[i]);
	}
}


void CMapGameController::update()
{
	float resultTime = ofGetElapsedTimef();

	if (isIdle() && ShowScore)
	{
		if (resultTime - LastTimeEvent > 3.0f)
		{
			ShowScore = false;
		}
	}

	if (ButtonPressTime > 0 && (resultTime - ButtonPressTime) >= 5.0f)
	{
		ButtonPressTime = -1;
		ShowScore = false;
		lastCountdownDisplayed = -1;
	}

	eGameState sequence = GameSequence[CurrentGameSequence];
	if (sequence == GAME_STATE_SHOWMAPNAME)
	{
		// Do nothing in update
	}
	else if (sequence == GAME_STATE_PLAYANDSHOWCOUNTDOWN)
	{
		PlayAndShowCountDown(resultTime);
	}
	else if (sequence == GAME_STATE_SHOWINTERMIDEATERESULT)
	{
		// Do nothing in update
	}
	else if (sequence == GAME_STATE_SHOWFINALRESULT)
	{
		// Do nothing in update
	}

	int DeltaTime = GameSequenceTimings[CurrentGameSequence];
	if (DeltaTime > 0)  // -1 is infinite
	{
		if (resultTime - LastTimeEvent > DeltaTime)
		{
			if (pendingStopAfterWarning)
			{
				pendingStopAfterWarning = false;
				pendingRetryCountdown = false;
				CurrentGameSequence = static_cast<int>(GameSequence.size()) - 1;
			}
			else if (pendingRetryCountdown)
			{
				pendingRetryCountdown = false;
				CurrentGameSequence = 1; // GAME_STATE_PLAYANDSHOWCOUNTDOWN
			}
			else
			{
				CurrentGameSequence++;
				if (CurrentGameSequence >= static_cast<int>(GameSequence.size()))
					CurrentGameSequence = static_cast<int>(GameSequence.size()) - 1;
			}

			InitiateGameSequence();
		}
	}
}

void CMapGameController::PlayAndShowCountDown(float resultTime)
{
	if (!fboProjWindow.isAllocated())
		return;

	if (ButtonPressTime > 0 && resultTime - ButtonPressTime < 5.0f)
	{
		// Button has been pressed and score is shown
		return;
	}

	ButtonPressTime = -1;

	int DeltaTime = GameSequenceTimings[CurrentGameSequence];
	int timeleft = std::max(0, DeltaTime - static_cast<int>(resultTime - LastTimeEvent));
	if (timeleft == lastCountdownDisplayed)
	{
		return;
	}
	lastCountdownDisplayed = timeleft;

	const ofRectangle hudROI = getOrientedROI(projROI);
	fboProjWindow.begin();
	ofPushStyle();
	ofClear(0, 0, 0, 0);
	ofSetColor(255, 255, 255);

	std::string timeString = ofToString(timeleft);

	double sW = scoreFont.stringWidth(timeString);
	double sx = hudROI.x + (hudROI.width - sW - 70.0);
	double sy = hudROI.y + 70.0;

	scoreFont.drawString(timeString, sx, sy);

	if (timeleft < 4)
	{
		std::string warningString = "Hands Off!";
		double wsH = nameFont.stringHeight(warningString);
		double wsy = hudROI.y + (hudROI.height * 0.5 + wsH * 0.5);
		drawFittedMapString(nameFont, warningString, hudROI.x + hudROI.width * 0.5f, static_cast<float>(wsy), hudROI.width * 0.9f);
	}

	ofPopStyle();
	fboProjWindow.end();
}

void CMapGameController::DrawScoresOnFBO()
{
	if (!fboProjWindow.isAllocated())
		return;
	fboProjWindow.begin();
	ofPushStyle();
	ofClear(0, 0, 0, 0);

	DrawScoreTexts();

	ofPopStyle();
	fboProjWindow.end();
}

void CMapGameController::DrawScoreTexts()
{
	ofSetColor(10, 30, 200);
	const ofRectangle hudROI = getOrientedROI(projROI);
	const float marginX = std::min(60.0f, hudROI.width * 0.06f);
	const float tx = hudROI.x + marginX;
	const float maxW = std::max(50.0f, hudROI.width - marginX * 2.0f);
	const float topY = hudROI.y + 80.0f;
	const float botY = std::max(topY + 80.0f, hudROI.getMaxY() - 60.0f);
	drawFittedMapStringLeft(scoreFont, ScoreText, tx, topY, maxW);
	drawFittedMapStringLeft(scoreFont, HiScoreText, tx, botY, maxW);
}

void CMapGameController::drawScene()
{
	if (isIdle() && !ShowScore) return;

	eGameState sequence = GameSequence[CurrentGameSequence];
	if (ShowScore || sequence == GAME_STATE_SHOWINTERMIDEATERESULT || sequence == GAME_STATE_SHOWFINALRESULT)
	{
		if (matchResultImage.getWidth() > 0) {
			ofPushStyle();
			ofSetColor(255, 255, 255);
			matchResultImage.draw(0, 0);
			ofPopStyle();
		}

		if (doShowMatchResultContourLines)
			DrawMatchResultContourLines();
	}
	else if (sequence == GAME_STATE_CHECKFORISLAND)
	{
		if (doShowMatchResultContourLines)
			DrawMatchResultContourLines();
	}
}

void CMapGameController::drawHUD()
{
	if (isIdle() && !ShowScore) return;

	eGameState sequence = GameSequence[CurrentGameSequence];
	if (ShowScore || sequence == GAME_STATE_SHOWMAPNAME || sequence == GAME_STATE_SHOWSPLASHSCREEN ||
		sequence == GAME_STATE_PLAYANDSHOWCOUNTDOWN || sequence == GAME_STATE_CHECKFORISLAND ||
		sequence == GAME_STATE_SHOWINTERMIDEATERESULT || sequence == GAME_STATE_SHOWFINALRESULT)
	{
		if (fboProjWindow.isAllocated()) {
			ofPushStyle();
			ofEnableAlphaBlending();
			ofSetColor(255, 255, 255);
			fboProjWindow.getTexture().draw(0, 0);
			ofPopStyle();
		}
	}
}

void CMapGameController::drawMainWindow(float x, float y, float width, float height)
{
	if (isIdle() && !ShowScore) return;
	BaseGameController::drawMainWindow(x, y, width, height);
}

void CMapGameController::drawPreviewScene(float x, float y, float width, float height)
{
	eGameState sequence = GameSequence[CurrentGameSequence];
	if (ShowScore || sequence == GAME_STATE_SHOWINTERMIDEATERESULT || sequence == GAME_STATE_SHOWFINALRESULT)
	{
		if (matchResultImage.getWidth() > 0) {
			ofPushStyle();
			ofSetColor(255, 255, 255);
			matchResultImage.draw(x, y, width, height);
			ofPopStyle();
		}
		if (doShowMatchResultContourLines && projRes.x > 0 && projRes.y > 0) {
			ofPushMatrix();
			ofTranslate(x, y);
			ofScale(width / projRes.x, height / projRes.y);
			DrawMatchResultContourLines();
			ofPopMatrix();
		}
	}
	else if (sequence == GAME_STATE_CHECKFORISLAND)
	{
		if (doShowMatchResultContourLines && projRes.x > 0 && projRes.y > 0) {
			ofPushMatrix();
			ofTranslate(x, y);
			ofScale(width / projRes.x, height / projRes.y);
			DrawMatchResultContourLines();
			ofPopMatrix();
		}
	}
}

void CMapGameController::drawPreviewHUD(float x, float y, float width, float height)
{
	if (fboProjWindow.isAllocated()) {
		ofPushStyle();
		ofEnableAlphaBlending();
		ofSetColor(255, 255, 255);
		fboProjWindow.draw(x, y, width, height);
		ofPopStyle();
	}
}


bool  CMapGameController::InitiateGameSequence()
{
	ButtonPressTime = -1;
	ShowScore = false;
	lastCountdownDisplayed = -1;
	eGameState sequence = GameSequence[CurrentGameSequence];

	if (sequence == GAME_STATE_SHOWMAPNAME)
	{
		islandNameRevealed = true;
		CreateWelcomeScreen();
	}
	else if (sequence == GAME_STATE_SHOWSPLASHSCREEN)
	{
		CreateSplashScreen();
	}
	else if (sequence == GAME_STATE_PLAYANDSHOWCOUNTDOWN)
	{
		if (fboProjWindow.isAllocated()) {
			fboProjWindow.begin();
			ofClear(0, 0, 0, 0);
			fboProjWindow.end();
		}
	}
	else if (sequence == GAME_STATE_CHECKFORISLAND)
	{
		if (!CheckForIsland())
		{
			if (++CheckedForIsland >= 3)
			{
				// Allow "No Island Found!" warning to remain visible for this state's timing, then return to IDLE
				pendingStopAfterWarning = true;
				pendingRetryCountdown = false;
			}
			else
			{
				// Show warning for 3s then return cleanly to PLAYANDSHOWCOUNTDOWN (not SHOWSPLASHSCREEN)
				pendingRetryCountdown = true;
			}
		}
	}
	else if (sequence == GAME_STATE_SHOWINTERMIDEATERESULT)
	{
		if (!CreateIntermediateResult() && fboProjWindow.isAllocated())	
		{
			matchResultImage.clear();
			MatchResultContours.clear();
			matchContourMesh.clear();
			const ofRectangle hudROI = getOrientedROI(projROI);
			fboProjWindow.begin();
			ofPushStyle();
			ofClear(0, 0, 0, 0);
			ofSetColor(255, 255, 255);
			const std::string msg = "No Island Found!";
			const double sH = nameFont.stringHeight(msg);
			drawFittedMapString(nameFont, msg, hudROI.x + hudROI.width * 0.5f, static_cast<float>(hudROI.y + hudROI.height * 0.5 + sH * 0.5), hudROI.width * 0.9f);
			ofPopStyle();
			fboProjWindow.end();
		}
	}
	else if (sequence == GAME_STATE_SHOWFINALRESULT)
	{
		if (!CreateFinalResult() && fboProjWindow.isAllocated())
		{
			matchResultImage.clear();
			MatchResultContours.clear();
			matchContourMesh.clear();
			const ofRectangle hudROI = getOrientedROI(projROI);
			fboProjWindow.begin();
			ofPushStyle();
			ofClear(0, 0, 0, 0);
			ofSetColor(255, 255, 255);
			const std::string msg = "No Island Found!";
			const double sH = nameFont.stringHeight(msg);
			drawFittedMapString(nameFont, msg, hudROI.x + hudROI.width * 0.5f, static_cast<float>(hudROI.y + hudROI.height * 0.5 + sH * 0.5), hudROI.width * 0.9f);
			ofPopStyle();
			fboProjWindow.end();
		}
	}
	else if (sequence == GAME_STATE_IDLE)
	{
		islandNameRevealed = false;
		pendingStopAfterWarning = false;
		pendingRetryCountdown = false;
		CheckedForIsland = 0;
		matchResultImage.clear();
		MatchResultContours.clear();
		matchContourMesh.clear();
		if (fboProjWindow.isAllocated()) {
			fboProjWindow.begin();
			ofClear(0, 0, 0, 0);
			fboProjWindow.end();
		}
	}

	LastTimeEvent = ofGetElapsedTimef();
	return true;
}

bool CMapGameController::CreateIntermediateResult()
{
	if (!GetActualBinaryLandImage())
		return false;

	if (!ConnectedComponentAnalysis())
		return false;

	if (!MatchMap())
		return false;

	if (!ComputeProjectorMap())
		return false;

	if (!CreateScoreTexts(true))
		return false;

	DrawScoresOnFBO();

	return true;
}

bool CMapGameController::CheckForIsland()
{
	bool IslandFound = GetActualBinaryLandImage() && ConnectedComponentAnalysis();

	if (!fboProjWindow.isAllocated())
		return IslandFound;

	if (!IslandFound)
	{
		const ofRectangle hudROI = getOrientedROI(projROI);
		fboProjWindow.begin();
		ofPushStyle();
		ofClear(0, 0, 0, 0);
		ofSetColor(255, 255, 255);

		std::string warningString = "No Island Found!";
		double sH = nameFont.stringHeight(warningString);
		drawFittedMapString(nameFont, warningString, hudROI.x + hudROI.width * 0.5f, static_cast<float>(hudROI.y + hudROI.height * 0.5 + sH * 0.5), hudROI.width * 0.9f);

		ofPopStyle();
		fboProjWindow.end();
	}
	else
	{
		fboProjWindow.begin();
		ofClear(0, 0, 0, 0);
		fboProjWindow.end();

		CheckedForIsland = 0;
	}

	return IslandFound;
}

bool CMapGameController::CreateFinalResult()
{
	if (!GetActualBinaryLandImage())
		return false;

	if (!ConnectedComponentAnalysis())
		return false;

	if (!MatchMap())
		return false;

	if (!ComputeProjectorMap())
		return false;

	if (!CreateScoreTexts(false))
		return false;

	DrawScoresOnFBO();

	if (!UpdateScores())
		return false;
	return true;
}

bool CMapGameController::CreateWelcomeScreen()
{
	int actRef = referenceMapHandler.GetActualRef();
	if (actRef < 0 || actRef >= static_cast<int>(referenceMapHandler.ReferenceNames.size()) ||
	    actRef >= static_cast<int>(scoreTrackers.size()))
	{
		return false;
	}
	std::string RefMapName = referenceMapHandler.ReferenceNames[actRef];

	std::string HScoreText;

	bool isThereHighScore = false;
	int currentHScore = 0;

	std::string HscoreFname;
	if (scoreTrackers[actRef].getHighScore(currentHScore, HscoreFname) && currentHScore > 0)
	{
		isThereHighScore = true;
	}

	if (!isThereHighScore)
	{
		HScoreText = "No High-Score";
	}
	else
	{
		HScoreText = "High-Score: " + ofToString(currentHScore);
	}
	bool DrawRefImage = false;
	if (!fboProjWindow.isAllocated())
		return false;

	const ofRectangle hudROI = getOrientedROI(projROI);
	fboProjWindow.begin();
	ofPushStyle();
	ofClear(255, 255, 255, 255);

	// Where to draw map Splash image
	ofRectangle splashROI;
	splashROI.width = hudROI.getWidth() * 0.90;
	splashROI.height = hudROI.getHeight() * 0.90;
	splashROI.x = hudROI.x + (hudROI.width / 2 - splashROI.width / 2);
	splashROI.y = hudROI.y + (hudROI.height / 2 - splashROI.height / 2);

	if (DrawRefImage)
	{

		int actRef = referenceMapHandler.GetActualRef();
		std::string RefMap = referenceMapHandler.ReferenceMaps[actRef];
		std::string RefMapName = referenceMapHandler.ReferenceNames[actRef];

		std::string referenceImage = DataBaseDir + "ReferenceData/" + RefMap + "_Splash.png";

		ofImage temp;
		if (!temp.load(referenceImage))
		{
			ofLogVerbose("CMapGameController") << "CreateWelcomeScreen(): could not read " + referenceImage;
			ofPopStyle();
			fboProjWindow.end();
			return false;
		}
		double sW = temp.getWidth();
		double sH = temp.getHeight();
		if (sW == 0 || sH == 0)
		{
			ofLogVerbose("CMapGameController") << "splash image invalid";
			ofPopStyle();
			fboProjWindow.end();
			return false;
		}

		double scale = splashROI.getHeight() / sH;
		double sWn = scale * sW;
		double sHn = splashROI.getHeight();

		if (sWn > splashROI.getWidth())
		{
			scale = splashROI.getWidth() / sW;
			sHn = scale * sH;
			sWn = splashROI.getWidth();
		}

		ofSetColor(255, 255, 255);
		temp.draw(splashROI.x, splashROI.y, sWn, sHn);
	}

	ofSetColor(10, 30, 200);

	const float maxTextW = std::max(50.0f, hudROI.width * 0.90f);
	const float cx = hudROI.x + hudROI.width * 0.5f;
	std::string mapString = "Now Shape:";
	double sH = nameFont.stringHeight(mapString);
	double sy = hudROI.y + (hudROI.height * 0.5 - sH * 0.8);
	drawFittedMapString(nameFont, mapString, cx, static_cast<float>(sy), maxTextW);

	mapString = RefMapName;
	sH = nameFont.stringHeight(mapString);
	sy = hudROI.y + (hudROI.height * 0.5 + sH * 1.4);
	drawFittedMapString(nameFont, mapString, cx, static_cast<float>(sy), maxTextW);

	sH = scoreFont.stringHeight(HScoreText);
	sy = hudROI.y + hudROI.height - sH - 60.0;
	drawFittedMapString(scoreFont, HScoreText, cx, static_cast<float>(sy), maxTextW);

	ofPopStyle();
	fboProjWindow.end();

	return true;
}

bool CMapGameController::CreateSplashScreen()
{
	CheckedForIsland = 0;

	if (!fboProjWindow.isAllocated())
		return false;

	fboProjWindow.begin();
	ofPushStyle();
	ofClear(0, 0, 0, 0);

	double sW = splashScreen.getWidth();
	double sH = splashScreen.getHeight();
	if (sW == 0 || sH == 0)
	{
		ofPopStyle();
		fboProjWindow.end();
		ofLogVerbose("CreateSplashScreen") << "splash screen invalid";
		return false;
	}

	const ofRectangle hudROI = getOrientedROI(projROI);
	double scale = hudROI.getHeight() / sH;
	double sWn = scale * sW;
	double sHn = hudROI.getHeight();

	if (sWn > hudROI.getWidth())
	{
		scale = hudROI.getWidth() / sW;
		sHn = scale * sH;
		sWn = hudROI.getWidth();
	}

	double xs = hudROI.x + (hudROI.width / 2 - sWn / 2);
	double ys = hudROI.y + (hudROI.height / 2 - sHn / 2);

	ofClear(255, 255, 255, 255);
	ofSetColor(255, 255, 255);

	splashScreen.draw(xs, ys, sWn, sHn);
	ofPopStyle();
	fboProjWindow.end();
	return true;
}

bool CMapGameController::StartGame()
{
	if (!kinectProjector || !kinectProjector->isCalibrated() || referenceMapHandler.ReferenceMaps.empty())
	{
		ofLogWarning("CMapGameController") << "StartGame(): KinectProjector not calibrated or no reference maps loaded";
		return false;
	}
	if (GameSequence[CurrentGameSequence] != GAME_STATE_IDLE)
	{
		CurrentGameSequence = static_cast<int>(GameSequence.size()) - 1;
		ShowScore = false;
		ButtonPressTime = -1;
		islandNameRevealed = false;
		pendingStopAfterWarning = false;
		pendingRetryCountdown = false;
		lastCountdownDisplayed = -1;
		matchResultImage.clear();
		MatchResultContours.clear();
		matchContourMesh.clear();
		if (fboProjWindow.isAllocated()) {
			fboProjWindow.begin();
			ofClear(0, 0, 0, 0);
			fboProjWindow.end();
		}
		return false;
	}

	ShowScore = false;
	ButtonPressTime = -1;
	islandNameRevealed = false;
	pendingStopAfterWarning = false;
	pendingRetryCountdown = false;
	lastCountdownDisplayed = -1;
	CheckedForIsland = 0;
	matchResultImage.clear();
	MatchResultContours.clear();
	matchContourMesh.clear();
	referenceMapHandler.CycleMap();
	projROI = kinectProjector->getProjectorActiveROI();
	CurrentGameSequence = 0;
	InitiateGameSequence();

	return true;
}

bool CMapGameController::ButtonPressed()
{
	eGameState sequence = GameSequence[CurrentGameSequence];
	if (sequence == GAME_STATE_PLAYANDSHOWCOUNTDOWN && islandNameRevealed && ButtonPressTime < 0.0f)
	{
		float resultTime = ofGetElapsedTimef();

		int DeltaTime = GameSequenceTimings[CurrentGameSequence];
		int timeleft = DeltaTime - static_cast<int>(resultTime - LastTimeEvent);

		if (timeleft > 13)
		{
			const bool matched = CreateIntermediateResult();
			if (!matched)
			{
				matchResultImage.clear();
				MatchResultContours.clear();
				matchContourMesh.clear();
				if (fboProjWindow.isAllocated())
				{
					const ofRectangle hudROI = getOrientedROI(projROI);
					fboProjWindow.begin();
					ofPushStyle();
					ofClear(0, 0, 0, 0);
					ofSetColor(255, 255, 255);
					const std::string msg = "No Island Found!";
					const double sH = nameFont.stringHeight(msg);
					drawFittedMapString(nameFont, msg, hudROI.x + hudROI.width * 0.5f, static_cast<float>(hudROI.y + hudROI.height * 0.5 + sH * 0.5), hudROI.width * 0.9f);
					ofPopStyle();
					fboProjWindow.end();
				}
				ButtonPressTime = ofGetElapsedTimef();
				ShowScore = true;
				lastCountdownDisplayed = -1;
				return true;
			}

			LastTimeEvent -= 8.0f;
			ButtonPressTime = ofGetElapsedTimef();
			ShowScore = true;
			lastCountdownDisplayed = -1;
		}
	}
	return true;
}

bool CMapGameController::EndButtonPressed()
{
	ButtonPressTime = -1;
	ShowScore = false;
	lastCountdownDisplayed = -1;
	pendingStopAfterWarning = false;
	pendingRetryCountdown = false;
	CurrentGameSequence = static_cast<int>(GameSequence.size()) - 1;

	InitiateGameSequence();
	return true;
}

void CMapGameController::TestMe()
{
	if (!ConnectedComponentAnalysis())
		return;
	if (!MatchMap())
		return;
	ComputeProjectorMap();
}

void CMapGameController::RealTimeTestMe()
{
	if (!GetActualBinaryLandImage())
		return;

	if (!ConnectedComponentAnalysis())
		return;

	if (!MatchMap())
		return;

	if (!ComputeProjectorMap())
		return;

	if (!CreateScoreTexts(false))
		return;

	DrawScoresOnFBO();

	if (!UpdateScores())
		return;

	ShowScore = true;
	LastTimeEvent = ofGetElapsedTimef();
}

void CMapGameController::DebugTestMe()
{
	BinaryLandImage.clear();
	if (!ConnectedComponentAnalysis())
		return;

	if (!MatchMap())
		return;

	if (!ComputeProjectorMap())
		return;

	if (!CreateScoreTexts(false))
		return;

	DrawScoresOnFBO();

	ShowScore = true;
	LastTimeEvent = ofGetElapsedTimef();
}

bool CMapGameController::isIdle()
{
	return(GameSequence[CurrentGameSequence] == GAME_STATE_IDLE);
}


void CMapGameController::setProjectorRes(ofVec2f& PR)
{
	projRes.x = std::max(1.0f, PR.x);
	projRes.y = std::max(1.0f, PR.y);
	projROI = ofRectangle(0, 0, projRes.x, projRes.y);

	fboProjWindow.allocate(static_cast<int>(projRes.x), static_cast<int>(projRes.y), GL_RGBA);
	fboProjWindow.begin();
	ofClear(0, 0, 0, 0);
	fboProjWindow.end();
}

void CMapGameController::setKinectRes(ofVec2f& KR)
{
	kinectRes = KR;
}

void CMapGameController::setKinectROI(ofRectangle &KROI)
{
	kinectROI = KROI;
	ROI.x = kinectROI.x;
	ROI.y = kinectROI.y;
	ROI.width = kinectROI.width;
	ROI.height = kinectROI.height;
}

ofRectangle CMapGameController::getKinectROI()
{
	return kinectROI;
}

void CMapGameController::setDebug(bool flag)
{
	debugOn = flag;
	// By default the application looks in data
	debugBaseDir = "mapGame/DebugFiles/";
}

bool CMapGameController::GetActualBinaryLandImage()
{
	if (!kinectProjector)
		return false;
	ofLogVerbose("GetActualDepthImage") << "getting raw land data ";

	std::string BinOutName = debugBaseDir + "BinaryLandImage.png";
	
	if (!kinectProjector->getBinaryLandImage(BinaryLandImage))
		return false;

	if (debugOn)
	{
		ofxCSG::ensureParentDirectory(BinOutName, true);
		ofSaveImage(BinaryLandImage.getPixels(), BinOutName);
	}
	
	ofLogVerbose("GetActualDepthImage") << "done getting raw land ";
	return true;
}

void CMapGameController::RemoveBorderBlobs(cv::Mat& image)
{
	if (image.empty() || image.rows < 2 || image.cols < 2)
		return;
	const uchar white(255);

	// do top and bottom row
	for (int y = 0; y < image.rows; y += image.rows - 1)
	{
		uchar* row = image.ptr<uchar>(y);
		for (int x = 0; x < image.cols; ++x)
		{
			if (row[x] == white)
			{
				cv::floodFill(image, cv::Point(x, y), cv::Scalar(0), (cv::Rect*)0, cv::Scalar(), cv::Scalar(200));
			}
		}
	}
	// fix left and right sides
	for (int y = 0; y < image.rows; ++y)
	{
		uchar* row = image.ptr<uchar>(y);
		for (int x = 0; x < image.cols; x += image.cols - 1)
		{
			if (row[x] == white)
			{
				cv::floodFill(image, cv::Point(x, y), cv::Scalar(0), (cv::Rect*)0, cv::Scalar(), cv::Scalar(200));
			}
		}
	}
}

bool CMapGameController::WriteGreyOpenCVMat(cv::Mat &img, const std::string &fname)
{
	if (img.empty() || img.cols <= 0 || img.rows <= 0)
		return false;
	cv::Mat t;
	img.copyTo(t);  // Do a temporary copy to avoid trouble with ROI definitions and data boundaries

	unsigned char *input = (unsigned char*)(t.data);
	ofxCvGrayscaleImage img2;
	img2.setUseTexture(false);
	img2.setFromPixels(input, t.cols, t.rows);
	ofxCSG::ensureParentDirectory(fname, true);
	return ofSaveImage(img2.getPixels(), fname);
}

bool CMapGameController::WriteRGBOpenCVMat(cv::Mat &img, const std::string &fname)
{
	if (img.empty() || img.cols <= 0 || img.rows <= 0)
		return false;
	cv::Mat t;
	img.copyTo(t);  // Do a temporary copy to avoid trouble with ROI definitions and data boundaries

	unsigned char *input = (unsigned char*)(t.data);
	ofxCvColorImage img2;
	img2.setUseTexture(false);
	img2.setFromPixels(input, t.cols, t.rows);
	ofxCSG::ensureParentDirectory(fname, true);
	return ofSaveImage(img2.getPixels(), fname);
}


void CMapGameController::SetupGameSequence()
{
	GameSequence.push_back(GAME_STATE_SHOWSPLASHSCREEN);
	GameSequenceTimings.push_back(3);

	GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	GameSequenceTimings.push_back(30);

	GameSequence.push_back(GAME_STATE_CHECKFORISLAND);
	GameSequenceTimings.push_back(3);

	GameSequence.push_back(GAME_STATE_SHOWMAPNAME);
	GameSequenceTimings.push_back(3);

	GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	GameSequenceTimings.push_back(180);

	//GameSequence.push_back(GAME_STATE_SHOWINTERMIDEATERESULT);
	//GameSequenceTimings.push_back(5);

	//GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	//GameSequenceTimings.push_back(60);

	//GameSequence.push_back(GAME_STATE_SHOWINTERMIDEATERESULT);
	//GameSequenceTimings.push_back(5);

	////GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	////GameSequenceTimings.push_back(20);

	////GameSequence.push_back(GAME_STATE_SHOWINTERMIDEATERESULT);
	////GameSequenceTimings.push_back(5);

	//GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	//GameSequenceTimings.push_back(30);

	GameSequence.push_back(GAME_STATE_SHOWFINALRESULT);
	GameSequenceTimings.push_back(5);

	GameSequence.push_back(GAME_STATE_IDLE);
	GameSequenceTimings.push_back(-1); // Indefinite

	CurrentGameSequence = GameSequence.size()-1; // Set to IDLE by default
}

bool CMapGameController::ComputeWhereInSequence(int &currentStep, int &totalSteps)
{
	totalSteps = 0;
	currentStep = 0;
	for (int i = 0; i < GameSequence.size(); i++)
	{
		if (GameSequence[i] == GAME_STATE_PLAYANDSHOWCOUNTDOWN)
		{
			totalSteps++;
			if (i == CurrentGameSequence)
			{
				currentStep = totalSteps;
			}
		}
	}
	return true;
}

bool CMapGameController::ConnectedComponentAnalysis()
{
	matchResultImage.clear();
	MatchResultContours.clear();
	matchContourMesh.clear();
	std::string iThres = debugBaseDir + "BinaryLandImage.png";

	std::string onameRoiPng = debugBaseDir + "HeightMap_ROI.png";
	std::string oNoBord = debugBaseDir + "HM_cutout_noBorderBlobs.png";
	std::string oMaxBlob = debugBaseDir + "HM_cutout_maxBlob.png";

	cv::Mat M;
	if (BinaryLandImage.width == 0)
	{
		if (!SafeReadBinaryImage(M, iThres))
		{
			ofLogVerbose("CMapGameController") << "ConnectedComponentAnalysis(): could not read BinaryLandImage.png";
			return false;
		}
	}
	else
	{
		M = ofxCv::toCv(BinaryLandImage);
	}

	cv::Rect safeROI = ROI & cv::Rect(0, 0, M.cols, M.rows);
	if (safeROI.width <= 0 || safeROI.height <= 0)
	{
		ofLogVerbose("CMapGameController") << "ConnectedComponentAnalysis(): invalid ROI";
		return false;
	}
	lastSafeROI = safeROI;
	cv::Mat bw = M(safeROI).clone();

	if (debugOn)
	{
		WriteGreyOpenCVMat(bw, onameRoiPng);
	}

	RemoveBorderBlobs(bw);

	if (debugOn)
	{
		WriteGreyOpenCVMat(bw, oNoBord);
	}

	std::vector<std::vector<cv::Point> > contours;
	cv::findContours(bw, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
	if (contours.empty())
	{
		ofLogVerbose("CMapGameController") << "ConnectedComponentAnalysis(): could not find any contours";
		return false;
	}
	double maxArea = -1.0;
	int maxID = -1;

	for (size_t i = 0; i < contours.size(); i++)
	{
		double area = cv::contourArea(contours[i]);
		if (area > maxArea)
		{
			maxArea = area;
			maxID = static_cast<int>(i);
		}
	}
	if (maxID < 0)
	{
		return false;
	}
	ofLogVerbose("CMapGameController") << "Found max contour with area " << maxArea << " (" << contours[maxID].size() << " vertices)";

	maxBLOBImage = cv::Mat::zeros(bw.size(), CV_8UC1);
	drawContours(maxBLOBImage, contours, maxID, 255, cv::FILLED, 8); // Draws as a filled image

	if (debugOn)
	{
		WriteGreyOpenCVMat(maxBLOBImage, oMaxBlob);
	}

	double BLOBArea = cv::sum(maxBLOBImage)[0] / 255.0;
	double MaxPossible = static_cast<double>(safeROI.width) * static_cast<double>(safeROI.height);
	if (MaxPossible <= 0.0)
	{
		return false;
	}
	double occupPercent = BLOBArea / MaxPossible;
	if (occupPercent < 0.05)
	{
		ofLogVerbose("CMapGameController") << "ConnectedComponentAnalysis(): Max BLOB area too small";
		return false;
	}

	MatchResultContours.clear();
	MatchResultContours.reserve(contours[maxID].size());

	// Store contours in projector coordinates
	if (kinectProjector) {
		for (size_t i = 0; i < contours[maxID].size(); i++)
		{
			cv::Point pc = contours[maxID][i];
			pc.x += safeROI.x;
			pc.y += safeROI.y;

			ofVec2f tp = kinectProjector->kinectCoordToProjCoord(pc.x, pc.y);
			MatchResultContours.push_back(tp);
		}
	}

	// Prebuild thick quad-ribbon mesh for GL 3.2 Core rendering
	matchContourMesh.clear();
	matchContourMesh.setMode(OF_PRIMITIVE_TRIANGLES);
	if (MatchResultContours.size() >= 2) {
		const float halfW = 2.5f;
		const size_t n = MatchResultContours.size();
		for (size_t i = 0; i < n; ++i) {
			const ofVec2f& p1 = MatchResultContours[i];
			const ofVec2f& p2 = MatchResultContours[(i + 1) % n];
			const ofVec2f diff = p2 - p1;
			const float len = diff.length();
			if (len < 1e-4f) continue;
			const ofVec2f perp(-diff.y / len * halfW, diff.x / len * halfW);
			const ofVec3f a(p1.x - perp.x, p1.y - perp.y, 0.0f);
			const ofVec3f b(p1.x + perp.x, p1.y + perp.y, 0.0f);
			const ofVec3f c(p2.x + perp.x, p2.y + perp.y, 0.0f);
			const ofVec3f d(p2.x - perp.x, p2.y - perp.y, 0.0f);
			matchContourMesh.addVertex(a);
			matchContourMesh.addVertex(b);
			matchContourMesh.addVertex(c);
			matchContourMesh.addVertex(a);
			matchContourMesh.addVertex(c);
			matchContourMesh.addVertex(d);
		}
	}

	return true;
}


void CMapGameController::ComputeLandmarksFromTemplate(cv::Mat& I, std::vector<cv::Point2f> &LMs)
{
	LMs.clear();

	int maxx = 0;
	int minx = I.cols;
	int maxy = 0;
	int miny = I.rows;

	// Find template size
	for (int i = 0; i < I.rows; ++i)
	{
		const uchar *p = I.ptr<uchar>(i);
		for (int j = 0; j < I.cols; ++j)
		{
			if (p[j] > 0)
			{
				if (i > maxy)
					maxy = i;
				if (i < miny)
					miny = i;
				if (j > maxx)
					maxx = j;
				if (j < minx)
					minx = j;
			}
		}
	}

	// Squeeze it 20% not to get extreme points
	double W = maxx - minx;
	double H = maxy - miny;
	maxx = minx + W * 0.80;
	minx = minx + W * 0.20;
	maxy = miny + H * 0.80;
	miny = miny + H * 0.20;

	int nx = 5;
	int ny = 5;

	for (int x = 0; x < nx; x++)
	{
		double LMx = (double)minx + x / (double)(nx - 1) * (double)(maxx - minx);
		for (int y = 0; y < ny; y++)
		{
			double LMy = (double)miny + y / (double)(ny - 1) * (double)(maxy - miny);

			LMs.push_back(cv::Point2f(LMx, LMy));
		}
	}
}

bool  CMapGameController::CheckCollinear(cv::Point2f p1, cv::Point2f p2, cv::Point2f p3)
{
	cv::Point2f a = p2 - p1;
	cv::Point2f b = p3 - p1;
	double la = sqrt(a.x * a.x + a.y * a.y);
	double lb = sqrt(b.x * b.x + b.y * b.y);
	if (la == 0 || lb == 0)
		return true;

	a.x = a.x / la;
	a.y = a.y / la;
	b.x = b.x / lb;
	b.y = b.y / lb;
	double Dot = std::abs(a.dot(b));
	if (Dot > 0.98)
		return true;

	return false;
}

bool CMapGameController::SelectFourGoodLms(std::vector<cv::Point2f> &LMs, std::vector<int> &goodIds)
{
	int xmin = lastSafeROI.x;
	int ymin = lastSafeROI.y;
	int xmax = lastSafeROI.x + lastSafeROI.width;
	int ymax = lastSafeROI.y + lastSafeROI.height;

	// Select first LM
	bool found = false;
	for (int i = 0; i < LMs.size() && !found; i++)
	{
		if (LMs[i].x >= xmin && LMs[i].x < xmax && LMs[i].y >= ymin && LMs[i].y < ymax)
		{
			goodIds.push_back(i);
			found = true;
		}
	}
	if (!found)
	{
		std::cerr << "Could not find 1. landmark" << std::endl;
		return false;
	}

	// Select second LM - some distance from LM 1
	double maxD = 5;
	int idx = -1;
	for (int i = 0; i < LMs.size(); i++)
	{
		if (i != goodIds[0])
		{
			if (LMs[i].x >= xmin && LMs[i].x < xmax && LMs[i].y >= ymin && LMs[i].y < ymax)
			{
				double D = cv::norm(LMs[goodIds[0]] - LMs[i]);
				if (D > maxD)
				{
					idx = i;
					maxD = D;
				}
			}
		}
	}
	if (idx == -1)
	{
		std::cerr << "Could not find 2. landmark" << std::endl;
		return false;
	}
	else
	{
		goodIds.push_back(idx);
	}


	// Select third LM - some distance from LM 1 and 2 and not collinear
	maxD = 5;
	idx = -1;
	for (int i = 0; i < LMs.size(); i++)
	{
		if (i != goodIds[0] && i != goodIds[1])
		{
			if (LMs[i].x >= xmin && LMs[i].x < xmax && LMs[i].y >= ymin && LMs[i].y < ymax)
			{
				double D1 = cv::norm(LMs[goodIds[0]] - LMs[i]);
				double D2 = cv::norm(LMs[goodIds[1]] - LMs[i]);
				double Dmin = std::min(D1, D2);
				if (Dmin > maxD)
				{
					if (!CheckCollinear(LMs[goodIds[0]], LMs[goodIds[1]], LMs[i]))
					{
						idx = i;
						maxD = Dmin;
					}
				}
			}
		}
	}
	if (idx == -1)
	{
		std::cerr << "Could not find 3. landmark" << std::endl;
		return false;
	}
	else
	{
		goodIds.push_back(idx);
	}

	// Select fourth LM - some distance from LM 1, 2 and 3 and not collinear with any combi
	maxD = 5;
	idx = -1;
	for (int i = 0; i < LMs.size(); i++)
	{
		if (i != goodIds[0] && i != goodIds[1] && i != goodIds[2])
		{
			if (LMs[i].x >= xmin && LMs[i].x < xmax && LMs[i].y >= ymin && LMs[i].y < ymax)
			{
				double D1 = cv::norm(LMs[goodIds[0]] - LMs[i]);
				double D2 = cv::norm(LMs[goodIds[1]] - LMs[i]);
				double D3 = cv::norm(LMs[goodIds[2]] - LMs[i]);
				double Dmin = std::min(D1, D2);
				Dmin = std::min(Dmin, D3);
				if (Dmin > maxD)
				{
					if (!CheckCollinear(LMs[goodIds[0]], LMs[goodIds[1]], LMs[i]) &&
						!CheckCollinear(LMs[goodIds[0]], LMs[goodIds[2]], LMs[i]) &&
						!CheckCollinear(LMs[goodIds[1]], LMs[goodIds[2]], LMs[i]))
					{
						idx = i;
						maxD = Dmin;
					}
				}
			}
		}
	}
	if (idx == -1)
	{
		std::cerr << "Could not find 4. landmark" << std::endl;
		return false;
	}
	else
	{
		goodIds.push_back(idx);
	}

	return true;
}



bool CMapGameController::ComputeCM(const cv::Mat& I, double& CMx, double& CMy)
{
	CMx = 0;
	CMy = 0;
	int N = 0;

	// Compute CM
	for (int i = 0; i < I.rows; ++i)
	{
		const uchar *p = I.ptr<uchar>(i);
		for (int j = 0; j < I.cols; ++j)
		{
			if (p[j] > 0)
			{
				CMx += j;
				CMy += i;
				N++;
			}
		}
	}
	if (N == 0)
		return false;

	CMx /= N;
	CMy /= N;

	return true;
}

bool CMapGameController::ReferenceToCM(cv::Mat& I, cv::Mat& Iout, double &rCMx, double &rCMy)
{
	rCMx = 0;
	rCMy = 0;

	if (!ComputeCM(I, rCMx, rCMy))
	{
		std::cout << "Could not compute CM" << std::endl;
		return false;
	}

	double midX = I.cols / 2.0;
	double midY = I.rows / 2.0;

//	std::cout << "CM: " << rCMx << ", " << rCMy << " mid: " << midX << ", " << midY << std::endl;

	double tX = midX - rCMx;
	double tY = midY - rCMy;

	cv::Mat trans_mat = cv::Mat::zeros(2, 3, CV_32FC1);
	trans_mat.at<float>(0, 0) = 1;
	trans_mat.at<float>(1, 1) = 1;
	trans_mat.at<float>(0, 2) = tX;
	trans_mat.at<float>(1, 2) = tY;

	warpAffine(I, Iout, trans_mat, Iout.size());
	return true;
}

bool CMapGameController::SafeReadBinaryImage(cv::Mat &img, const std::string &fname)
{
	ofImage temp;
	if (!temp.load(fname))
	{
		ofLogVerbose("CMapGameController") << "SafeReadBinaryImage(): could not read " + fname;
		return false;
	}
	cv::Mat t1 = ofxCv::toCv(temp.getPixels());
	if (t1.empty())
		return false;

	cv::Mat t2;
	if (t1.channels() == 3)
		cv::cvtColor(t1, t2, cv::COLOR_RGB2GRAY);
	else if (t1.channels() == 4)
		cv::cvtColor(t1, t2, cv::COLOR_RGBA2GRAY);
	else if (t1.channels() == 2)
		cv::extractChannel(t1, t2, 0);
	else
		t1.copyTo(t2);
	
	cv::normalize(t2, img, 0, 255, cv::NORM_MINMAX);
	cv::threshold(img, img, 127, 255, cv::THRESH_BINARY);
	return true;
}

void CMapGameController::CompareImages(cv::Mat& I, cv::Mat& T, int Xi, int Yi, cv::Mat& MatchImage, double &DSC, int precomputedNI)
{
	const bool writeMatch = !MatchImage.empty() && MatchImage.rows == I.rows && MatchImage.cols == I.cols && MatchImage.type() == CV_8UC3;
	int dX = (Xi - T.cols / 2);
	int dY = (Yi - T.rows / 2);

	int match = 0;
	const int NI = (precomputedNI >= 0) ? precomputedNI : cv::countNonZero(I);
	int NT = 0;
	for (int i = 0; i < T.rows; ++i)
	{
		const int Ii = i + dY;
		const bool rowInBounds = (Ii >= 0 && Ii < I.rows);
		const uchar *pI = rowInBounds ? I.ptr<uchar>(Ii) : nullptr;
		const uchar *pT = T.ptr<uchar>(i);
		cv::Vec3b *pMatch = (writeMatch && rowInBounds) ? MatchImage.ptr<cv::Vec3b>(Ii) : nullptr;
		for (int j = 0; j < T.cols; ++j)
		{
			const bool Ton = (pT[j] >= 128);
			if (Ton)
				NT++;

			if (!rowInBounds)
				continue;

			const int Ij = j + dX;
			if (Ij >= 0 && Ij < I.cols)
			{
				const bool Ion = (pI[Ij] > 0);
				if (Ion && Ton)
				{
					match++;
					if (writeMatch)
						pMatch[Ij] = cv::Vec3b(0, 255, 0);
				}
				else if (writeMatch && Ion && !Ton)
				{
					pMatch[Ij] = cv::Vec3b(128, 0, 0);
				}
				else if (writeMatch && !Ion && Ton)
				{
					pMatch[Ij] = cv::Vec3b(0, 0, 128);
				}
			}
		}
	}
	DSC = (NI + NT > 0) ? (2.0 * static_cast<double>(match) / static_cast<double>(NI + NT)) : 0.0;
}


bool CMapGameController::MatchMap()
{
	int actRef = referenceMapHandler.GetActualRef();
	if (actRef < 0 || actRef >= static_cast<int>(referenceMapHandler.ReferenceMaps.size()))
		return false;
	std::string RefMap = referenceMapHandler.ReferenceMaps[actRef];

	std::string FoundMap = debugBaseDir + "HM_cutout_maxBlob.png";

	std::string referenceMap = DataBaseDir + "ReferenceData/" + RefMap + "_GT.png";
	std::string ScaledTransRef = debugBaseDir + RefMap + "_GT_scaled_trans.png";
	std::string BestMatchOut = debugBaseDir + "BestMatchImage.png";
	std::string LMsinOrgDepthOut = ofToDataPath(debugBaseDir + "LMsinRawDepthImage.txt", true);
	std::string LMsinRefOut = ofToDataPath(debugBaseDir + "LMsinReferenceImage.txt", true);

	cv::Mat fMap;
	if (!maxBLOBImage.empty())
	{
		fMap = maxBLOBImage;
	}
	else
	{
		if (!SafeReadBinaryImage(fMap, FoundMap))
			return false;
	}
	if (fMap.empty())
		return false;

	cv::Mat refMap;
	auto cacheIt = gtMapCache.find(referenceMap);
	if (cacheIt != gtMapCache.end())
	{
		refMap = cacheIt->second;
	}
	else
	{
		if (!SafeReadBinaryImage(refMap, referenceMap) || refMap.empty())
			return false;
		gtMapCache[referenceMap] = refMap;
	}

	std::vector<cv::Point2f> AutoLMs;
	ComputeLandmarksFromTemplate(refMap, AutoLMs);
	if (AutoLMs.size() < 4)
		return false;

	cv::Rect bbox = cv::boundingRect(refMap);
	if (bbox.width <= 0 || bbox.height <= 0)
	{
		ofLogWarning("CMapGameController") << "MatchMap(): empty reference map bounding box";
		return false;
	}
	const int bx0 = std::max(0, bbox.x - 2);
	const int by0 = std::max(0, bbox.y - 2);
	const int bx1 = std::min(refMap.cols, bbox.x + bbox.width + 2);
	const int by1 = std::min(refMap.rows, bbox.y + bbox.height + 2);
	cv::Mat croppedRef = refMap(cv::Rect(bx0, by0, bx1 - bx0, by1 - by0));

	std::vector<cv::Point2f> LMsCropped(AutoLMs.size());
	for (size_t i = 0; i < AutoLMs.size(); ++i)
	{
		LMsCropped[i] = cv::Point2f(AutoLMs[i].x - static_cast<float>(bx0), AutoLMs[i].y - static_cast<float>(by0));
	}

	double AfMap = cv::sum(fMap)[0] / 255.0;
	double ArefMap = cv::sum(croppedRef)[0] / 255.0;

	if (AfMap <= 0.0 || ArefMap <= 0.0)
	{
		ofLogWarning("CMapGameController") << "MatchMap(): empty island or reference map";
		return false;
	}

	std::cout << "Area found " << AfMap << " ref " << ArefMap << std::endl;
	double factor = sqrt(AfMap / ArefMap);
	if (!std::isfinite(factor) || factor <= 0.0)
	{
		return false;
	}

	const double minDim = static_cast<double>(std::min(croppedRef.cols, croppedRef.rows));
	const double maxDim = static_cast<double>(std::max(croppedRef.cols, croppedRef.rows));
	if (minDim <= 0.0)
		return false;
	const double minFactor = 8.0 / minDim;
	const double maxFactor = 2048.0 / maxDim;
	factor = std::clamp(factor, minFactor, std::max(minFactor, maxFactor));

	const int scaledW = std::max(8, static_cast<int>(std::round(croppedRef.cols * factor)));
	const int scaledH = std::max(8, static_cast<int>(std::round(croppedRef.rows * factor)));
	const double fx = static_cast<double>(scaledW) / static_cast<double>(croppedRef.cols);
	const double fy = static_cast<double>(scaledH) / static_cast<double>(croppedRef.rows);

	cv::Mat ScaledI;
	cv::resize(croppedRef, ScaledI, cv::Size(scaledW, scaledH), 0, 0, cv::INTER_AREA);
	if (ScaledI.empty())
	{
		return false;
	}
	cv::threshold(ScaledI, ScaledI, 127, 255, cv::THRESH_BINARY);

	// Apply scaling transformation to cropped LM
	cv::Mat TMat = cv::Mat::zeros(3, 3, CV_32FC1);
	TMat.at<float>(0, 0) = static_cast<float>(fx);
	TMat.at<float>(1, 1) = static_cast<float>(fy);
	TMat.at<float>(2, 2) = 1.0f;
	std::vector<cv::Point2f> LMsScaled(LMsCropped.size());
	cv::perspectiveTransform(LMsCropped, LMsScaled, TMat);

	double rCMx = 0;
	double rCMy = 0;
	if (!ComputeCM(ScaledI, rCMx, rCMy))
		return false;

	// Pad directly around center of mass BEFORE translating so no island ever clips
	const double maxRx = std::max(rCMx, static_cast<double>(ScaledI.cols) - rCMx);
	const double maxRy = std::max(rCMy, static_cast<double>(ScaledI.rows) - rCMy);
	const double maxRad = std::hypot(maxRx, maxRy);
	const int padS = static_cast<int>(std::ceil(2.0 * maxRad)) + 8;
	const double tX = padS * 0.5 - rCMx;
	const double tY = padS * 0.5 - rCMy;

	cv::Mat Ipad = cv::Mat::zeros(padS, padS, ScaledI.type());
	cv::Mat transMat = cv::Mat::zeros(2, 3, CV_32FC1);
	transMat.at<float>(0, 0) = 1.0f;
	transMat.at<float>(1, 1) = 1.0f;
	transMat.at<float>(0, 2) = static_cast<float>(tX);
	transMat.at<float>(1, 2) = static_cast<float>(tY);
	cv::warpAffine(ScaledI, Ipad, transMat, Ipad.size(), cv::INTER_NEAREST);

	if (debugOn)
	{
		WriteGreyOpenCVMat(Ipad, ScaledTransRef);
	}

	TMat = cv::Mat::zeros(3, 3, CV_32FC1);
	TMat.at<float>(0, 0) = 1.0f;
	TMat.at<float>(1, 1) = 1.0f;
	TMat.at<float>(2, 2) = 1.0f;
	TMat.at<float>(0, 2) = static_cast<float>(tX);
	TMat.at<float>(1, 2) = static_cast<float>(tY);
	std::vector<cv::Point2f> LMsScaledTrans(LMsScaled.size());
	cv::perspectiveTransform(LMsScaled, LMsScaledTrans, TMat);

	double CMx = 0;
	double CMy = 0;
	if (!ComputeCM(fMap, CMx, CMy))
	{
		std::cout << "Could not compute CM" << std::endl;
		return false;
	}

	double DSC = 0;
	double maxDSC = 0;
	double maxAngle = -1000;

	MinSearchAngle = -180.0;
	MaxSearchAngle = 180.0;

	// Coarse-to-fine 360-degree rotation search (5 deg step -> 1 deg refinement)
	const int NI = cv::countNonZero(fMap);
	cv::Mat emptyMatch;
	cv::Mat Irot(padS, padS, Ipad.type());
	const cv::Point2f center(padS / 2.0f, padS / 2.0f);

	double bestCoarseDSC = -1.0;
	double bestCoarseAngle = 0.0;
	for (double angle = MinSearchAngle; angle < MaxSearchAngle; angle += 5.0)
	{
		cv::Mat rotMat = cv::getRotationMatrix2D(center, angle, 1.0);
		cv::warpAffine(Ipad, Irot, rotMat, Irot.size());
		CompareImages(fMap, Irot, CMx, CMy, emptyMatch, DSC, NI);

		if (DSC > bestCoarseDSC)
		{
			bestCoarseDSC = DSC;
			bestCoarseAngle = angle;
		}
	}

	maxDSC = bestCoarseDSC;
	maxAngle = bestCoarseAngle;
	for (double angle = bestCoarseAngle - 4.0; angle <= bestCoarseAngle + 4.0; angle += 1.0)
	{
		cv::Mat rotMat = cv::getRotationMatrix2D(center, angle, 1.0);
		cv::warpAffine(Ipad, Irot, rotMat, Irot.size());
		CompareImages(fMap, Irot, CMx, CMy, emptyMatch, DSC, NI);

		if (DSC > maxDSC)
		{
			maxDSC = DSC;
			maxAngle = angle;
		}
	}
	std::cout << "Max DSC " << maxDSC << " at angle " << maxAngle << std::endl;

	double MinScore = 0.70;
	double MaxScore = 1;
	double finalScore = (maxDSC - MinScore) / (MaxScore - MinScore);
	finalScore = std::max(0.0, finalScore);
	Score = finalScore * 1000;

	cv::Mat rotMat = cv::getRotationMatrix2D(center, maxAngle, 1.0);
	cv::warpAffine(Ipad, Irot, rotMat, Irot.size());

	if (debugOn)
	{
		cv::Mat MatchImage = cv::Mat::zeros(fMap.size(), CV_8UC3);
		CompareImages(fMap, Irot, CMx, CMy, MatchImage, DSC, NI);
		WriteRGBOpenCVMat(MatchImage, BestMatchOut);
	}

	// Rotate landmarks around padded canvas center
	TMat = cv::Mat::zeros(3, 3, CV_32FC1);
	TMat.at<float>(2, 2) = 1.0f;
	for (int c = 0; c < 3; c++)
	{
		for (int r = 0; r < 2; r++)
		{
			TMat.at<float>(r, c) = static_cast<float>(rotMat.at<double>(r, c));
		}
	}
	std::vector<cv::Point2f> LMsScaledTransRot(AutoLMs.size());
	cv::perspectiveTransform(LMsScaledTrans, LMsScaledTransRot, TMat);

	// Translate landmarks to match CM of target in fMap
	const double targetTX = CMx - padS / 2.0;
	const double targetTY = CMy - padS / 2.0;
	TMat = cv::Mat::zeros(3, 3, CV_32FC1);
	TMat.at<float>(2, 2) = 1.0f;
	TMat.at<float>(0, 0) = 1.0f;
	TMat.at<float>(1, 1) = 1.0f;
	TMat.at<float>(0, 2) = static_cast<float>(targetTX);
	TMat.at<float>(1, 2) = static_cast<float>(targetTY);
	std::vector<cv::Point2f> LMsScaledTransRotT2(AutoLMs.size());
	cv::perspectiveTransform(LMsScaledTransRot, LMsScaledTransRotT2, TMat);

	// Translate landmarks from safeROI-local coords back to full depth image coords
	TMat.at<float>(0, 2) = static_cast<float>(lastSafeROI.x);
	TMat.at<float>(1, 2) = static_cast<float>(lastSafeROI.y);
	std::vector<cv::Point2f> LMsinOrgDepthImage(AutoLMs.size());
	cv::perspectiveTransform(LMsScaledTransRotT2, LMsinOrgDepthImage, TMat);

	std::vector<int> goodIds;
	if (!SelectFourGoodLms(LMsinOrgDepthImage, goodIds))
	{
		std::cout << "Something wrong with transformed landmarks" << std::endl;
		return false;
	}

	LMDepthImage.resize(goodIds.size());
	LMReferenceImage.resize(goodIds.size());

	for (size_t i = 0; i < goodIds.size(); i++)
	{
		LMDepthImage[i] = LMsinOrgDepthImage[goodIds[i]];
		LMReferenceImage[i] = AutoLMs[goodIds[i]];
	}

	if (debugOn)
	{
		ofxCSG::ensureParentDirectory(LMsinOrgDepthOut, false);
		std::ofstream fost2(LMsinOrgDepthOut.c_str());
		std::ofstream fost3(LMsinRefOut.c_str());
		for (size_t i = 0; i < goodIds.size(); i++)
		{
			fost2 << LMsinOrgDepthImage[goodIds[i]].x << " " << LMsinOrgDepthImage[goodIds[i]].y << std::endl;
			fost3 << AutoLMs[goodIds[i]].x << " " << AutoLMs[goodIds[i]].y << std::endl;
		}
	}

	return true;
}

bool CMapGameController::EstimateBorderColor(cv::Mat& RefImage, cv::Scalar& borderColor)
{
	if (RefImage.empty() || RefImage.cols <= 0 || RefImage.rows <= 0 || RefImage.channels() < 3)
	{
		return false;
	}
	double C0sum = 0;
	double C1sum = 0;
	double C2sum = 0;
	int npix = 0;

	const int ch = RefImage.channels();
	for (int y = 0; y < RefImage.rows; y++)
	{
		const uchar* row = RefImage.ptr<uchar>(y);
		const int leftIdx = 0;
		C0sum += row[leftIdx + 0];
		C1sum += row[leftIdx + 1];
		C2sum += row[leftIdx + 2];
		npix++;

		if (RefImage.cols > 1)
		{
			const int rightIdx = ch * (RefImage.cols - 1);
			C0sum += row[rightIdx + 0];
			C1sum += row[rightIdx + 1];
			C2sum += row[rightIdx + 2];
			npix++;
		}
	}

	if (npix <= 0)
	{
		return false;
	}

	borderColor = cv::Scalar(
		static_cast<uchar>(C0sum / npix),
		static_cast<uchar>(C1sum / npix),
		static_cast<uchar>(C2sum / npix));

	return true;
}

bool CMapGameController::UpdateScores()
{
	int ActualMap = referenceMapHandler.GetActualRef();
	if (ActualMap < 0 || ActualMap >= static_cast<int>(referenceMapHandler.ReferenceMaps.size()) ||
	    ActualMap >= static_cast<int>(scoreTrackers.size()) || ActualMap >= static_cast<int>(scoreFileNames.size()))
		return false;

	const int intScore = static_cast<int>(std::round(Score));
	bool isHighScore = false;
	int currentHScore = 0;

	std::string HscoreFname;
	if (!scoreTrackers[ActualMap].getHighScore(currentHScore, HscoreFname))
	{
		isHighScore = (intScore > 0);
	}
	else if (intScore > 0 && intScore > currentHScore)
	{
		isHighScore = true;
	}

	std::string fname = "";

	// Only dump hi-score images
	if (isHighScore)
	{
		fname = DataBaseDir + "Scores/" + referenceMapHandler.ReferenceMaps[ActualMap] + "_HiScoreMap_" + formatMapDateTimeString() + ".png";

		ofLogVerbose("AcquireScoreImage") << "writing score image ";

		const int cw = std::max(1, static_cast<int>(projRes.x));
		const int ch = std::max(1, static_cast<int>(projRes.y));
		ofFbo composite;
		composite.allocate(cw, ch, GL_RGBA);
		composite.begin();
		ofPushStyle();
		ofClear(0, 0, 0, 255);
		ofSetColor(255, 255, 255);
		ofPushMatrix();
		if (isInverted()) {
			ofTranslate(cw * 0.5f, ch * 0.5f);
			ofRotateDeg(180.0f);
			ofTranslate(-cw * 0.5f, -ch * 0.5f);
		}
		if (matchResultImage.isAllocated() && matchResultImage.getWidth() > 0)
		{
			matchResultImage.draw(0, 0, cw, ch);
		}
		if (doShowMatchResultContourLines)
		{
			DrawMatchResultContourLines();
		}
		ofPopMatrix();
		if (fboProjWindow.isAllocated())
		{
			ofEnableAlphaBlending();
			ofSetColor(255, 255, 255);
			fboProjWindow.draw(0, 0, cw, ch);
		}
		ofPopStyle();
		composite.end();

		ofPixels tempPixels;
		composite.readToPixels(tempPixels);

		ofxCSG::ensureParentDirectory(fname, true);
		ofSaveImage(tempPixels, fname);

		ofLogVerbose("AcquireScoreImage") << "wrote score image ";
	}
	
	scoreTrackers[ActualMap].AddScore(intScore, fname);
	scoreTrackers[ActualMap].SaveScoresXML(scoreFileNames[ActualMap]);
	ofLogVerbose("UpdateScores") << "Updated scores for " + referenceMapHandler.ReferenceMaps[ActualMap];
	return true;
}

bool CMapGameController::CreateScoreTexts(bool intermediate)
{
	int actRef = referenceMapHandler.GetActualRef();
	if (actRef < 0 || actRef >= static_cast<int>(referenceMapHandler.ReferenceNames.size()) ||
	    actRef >= static_cast<int>(scoreTrackers.size()))
		return false;
	std::string RefMapName = referenceMapHandler.ReferenceNames[actRef];

	std::stringstream ttext;
	int tscore = static_cast<int>(std::round(Score));
	if (intermediate)
		ttext << RefMapName + " Current Score: " << tscore;
	else
		ttext << RefMapName + " Final Score: " << tscore;
	ScoreText = ttext.str();

	HiScoreText = "";

	bool PrintHScore = !intermediate;
	if (PrintHScore)
	{
		bool isHighScore = false;
		int currentHScore = 0;

		std::string HscoreFname;
		if (!scoreTrackers[actRef].getHighScore(currentHScore, HscoreFname))
		{
			isHighScore = (tscore > 0);
		}
		else if (tscore > 0 && tscore > currentHScore)
		{
			isHighScore = true;
		}

		std::stringstream HScoreText;

		if (isHighScore)
		{
			HScoreText << "New High-Score! Great Job!";
		}
		else
		{
			int highScore = 0;
			std::string fname;
			scoreTrackers[actRef].getHighScore(highScore, fname);
			HScoreText << RefMapName + " High-Score: " << highScore;
		}
		HiScoreText = HScoreText.str();
	}
	return true;
}


bool CMapGameController::ComputeProjectorMap()
{
	if (!kinectProjector || !kinectProjector->isCalibrated())
		return false;

	if (LMDepthImage.size() != 4 || LMReferenceImage.size() != 4)
	{
		ofLogWarning("CMapGameController") << "ComputeProjectorMap(): expected 4 landmark pairs";
		return false;
	}

	const int pw = static_cast<int>(projRes.x);
	const int ph = static_cast<int>(projRes.y);
	if (pw < 2 || ph < 2)
		return false;

	std::vector<cv::Point2f> LMsProj(4);
	for (int i = 0; i < 4; i++)
	{
		ofVec2f tp = kinectProjector->kinectCoordToProjCoord(LMDepthImage[i].x, LMDepthImage[i].y);
		if (!std::isfinite(tp.x) || !std::isfinite(tp.y))
			return false;
		LMsProj[i].x = tp.x;
		LMsProj[i].y = tp.y;
	}

	int actRef = referenceMapHandler.GetActualRef();
	if (actRef < 0 || actRef >= static_cast<int>(referenceMapHandler.ReferenceMaps.size()) ||
	    actRef >= static_cast<int>(referenceMapHandler.ReferenceNames.size()))
		return false;
	std::string RefMap = referenceMapHandler.ReferenceMaps[actRef];

	std::string referenceImage = DataBaseDir + "ReferenceData/" + RefMap + ".png";

	cv::Mat RefImage;
	auto colorIt = colorMapCache.find(referenceImage);
	if (colorIt != colorMapCache.end())
	{
		RefImage = colorIt->second;
	}
	else
	{
		ofImage temp;
		temp.setUseTexture(false);
		if (!temp.load(referenceImage))
		{
			ofLogVerbose("CMapGameController") << "ComputeProjectorMap(): could not read " + referenceImage;
			return false;
		}
		temp.setImageType(OF_IMAGE_COLOR);
		cv::Mat loadedMat = ofxCv::toCv(temp.getPixels());
		if (loadedMat.empty() || loadedMat.cols <= 0 || loadedMat.rows <= 0)
			return false;
		RefImage = loadedMat.clone();
		colorMapCache[referenceImage] = RefImage;
	}

	try
	{
		cv::Mat finalTrans = cv::getPerspectiveTransform(LMReferenceImage, LMsProj);
		if (finalTrans.empty() || std::abs(cv::determinant(finalTrans)) < 1e-9)
		{
			ofLogWarning("CMapGameController") << "ComputeProjectorMap(): degenerate perspective homography";
			return false;
		}
		for (int r = 0; r < finalTrans.rows; ++r)
		{
			for (int c = 0; c < finalTrans.cols; ++c)
			{
				if (!std::isfinite(finalTrans.at<double>(r, c)))
					return false;
			}
		}

		cv::Mat IFinalOut = cv::Mat::zeros(ph, pw, RefImage.type());
		cv::Scalar borderColor(0, 0, 0);
		EstimateBorderColor(RefImage, borderColor);

		cv::warpPerspective(RefImage, IFinalOut, finalTrans, IFinalOut.size(), cv::INTER_CUBIC, cv::BORDER_CONSTANT, borderColor);

		unsigned char *ImgDat = (unsigned char*)(IFinalOut.data);
		matchResultImage.setFromPixels(ImgDat, IFinalOut.cols, IFinalOut.rows, OF_IMAGE_COLOR);
	}
	catch (const cv::Exception& e)
	{
		ofLogError("CMapGameController") << "ComputeProjectorMap() OpenCV exception: " << e.what();
		return false;
	}

	return true;
}


void CMapGameController::DrawMatchResultContourLines()
{
	if (matchContourMesh.getNumVertices() == 0) return;

	ofPushStyle();
	ofSetColor(255, 0, 0);
	matchContourMesh.draw();
	ofPopStyle();
}
