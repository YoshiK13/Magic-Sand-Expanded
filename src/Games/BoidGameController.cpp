/***********************************************************************
BoidGameController.cpp - Controller for a Sandbox animal game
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


#include "BoidGameController.h"

#include <algorithm>
#include <cmath>
#include <string>
//#include <direct.h>

CBoidGameController::CBoidGameController()
{
	gui = nullptr;
	DataBaseDir = "boidGame/";
	setDebug(false);

	GameDifficulty = 2;

	LastTimeEvent = ofGetElapsedTimef();
	SetupGameSequence();
	doFlippedDrawing = false;
	lastProjectionFlipped = false;
	guiInteractive = false;
	seekMotherModeActive = false;
	vehiclesFboHasContent = false;
	showMotherFish = false;
	showMotherRabbit = false;
	motherPlatformSize = 30.0f;
	Player1Score = 0.0;
	Player2Score = 0.0;
	Player1Food = 0.0;
	Player2Food = 0.0;
	Player1Skins = 0.0;
	Player2Skins = 0.0;
}

CBoidGameController::~CBoidGameController()
{
	delete gui;
	gui = nullptr;
}

void CBoidGameController::setup(std::shared_ptr<KinectProjector> const& k)
{
	kinectProjector = k;

	std::string SplashScreenFname = DataBaseDir + "art/BoidGameSplashScreen.png";
	if (!splashScreen.load(SplashScreenFname))
	{
		ofLogVerbose("CBoidGameController") << "could not read splash screen: " << SplashScreenFname;
	}

	ofTrueTypeFont::setGlobalDpi(72);
	if (!scoreFont.load("verdana.ttf", 64))
		ofLogWarning("CBoidGameController") << "Could not read font verdana.ttf (64)";
	if (!scoreFontSmall.load("verdana.ttf", 32))
		ofLogWarning("CBoidGameController") << "Could not read font verdana.ttf (32)";

	// Vehicles
	showMotherFish = false;
	showMotherRabbit = false;
	motherPlatformSize = 30;
	doFlippedDrawing = kinectProjector ? kinectProjector->getProjectionFlipped() : false;
	lastProjectionFlipped = doFlippedDrawing;

	setupGui();
}



void CBoidGameController::updateBOIDS()
{
	if (!kinectProjector) return;
	const bool currentProjFlipped = kinectProjector->getProjectionFlipped();
	if (currentProjFlipped != lastProjectionFlipped) {
		lastProjectionFlipped = currentProjFlipped;
		doFlippedDrawing = currentProjFlipped;
		if (gui) {
			if (auto* tgl = gui->getToggle("Draw flipped")) {
				tgl->setChecked(doFlippedDrawing);
			}
		}
	}
	Vehicle::setDrawFlipped(doFlippedDrawing);

	if (kinectProjector->isImageStabilized()) {
		for (auto & f : fish) {
			f.applyBehaviours(showMotherFish, fish, dangerBOIDS);
			f.update();
		}
		for (auto & r : rabbits) {
			r.applyBehaviours(showMotherRabbit, rabbits);
			r.update();
		}
		dangerBOIDS.clear();
		for (auto & s : sharks) {
			s.applyBehaviours(fish);
			s.update();
			dangerBOIDS.push_back(DangerousBOID(s.getLocation(), s.getVelocity(), s.getSize() * 4));
		}
		if (fboVehicles.isAllocated()) {
			fboVehicles.begin();
			ofClear(0, 0, 0, 0);
			drawVehicles();
			fboVehicles.end();
			vehiclesFboHasContent = true;
		}
	}
}



void CBoidGameController::update()
{
	float resultTime = ofGetElapsedTimef();

	eGameState sequence = GameSequence[CurrentGameSequence];
	if (sequence == GAME_STATE_PLAYANDSHOWCOUNTDOWN)
	{
		updateBOIDS();

		if (fboHUD.isAllocated()) {
			fboHUD.begin();
			ofClear(0, 0, 0, 0);
			if (kinectProjector && kinectProjector->isImageStabilized()) {
				ComputeScores();
			}
			DrawScoresOnFBO();
			PlayAndShowCountDown(resultTime);
			fboHUD.end();
		}
	}
	else if (sequence == GAME_STATE_SHOWINTERMIDEATERESULT)
	{
		// Do nothing in update
	}
	else if (sequence == GAME_STATE_SHOWFINALRESULT)
	{
		// Do nothing in update
	}
	else if (sequence == GAME_STATE_IDLE)
	{
		if (hasAnyVehicles())
		{
			updateBOIDS();
		}
		else if (vehiclesFboHasContent && fboVehicles.isAllocated())
		{
			fboVehicles.begin();
			ofClear(0, 0, 0, 0);
			fboVehicles.end();
			vehiclesFboHasContent = false;
		}
	}

	int DeltaTime = GameSequenceTimings[CurrentGameSequence];
	if (DeltaTime > 0)  // -1 is infinite
	{
		if (resultTime - LastTimeEvent > DeltaTime)
		{
			CurrentGameSequence++;
			if (CurrentGameSequence >= static_cast<int>(GameSequence.size()))
				CurrentGameSequence = static_cast<int>(GameSequence.size()) - 1;

			InitiateGameSequence();
		}
	}
	if (gui && guiInteractive) {
		gui->update();
	}
}

void CBoidGameController::ComputeScores()
{
	Player1Score = 0;
	Player2Score = 0;
	if (!kinectProjector || !kinectProjector->isImageStabilized()) {
		return;
	}

	const double dtScale = std::clamp(static_cast<double>(ofGetLastFrameTime()), 0.0, 0.1) * 60.0;
	const double xmid = kinectROI.x + kinectROI.width / 2.0;
	const double ymid = kinectROI.y + kinectROI.height / 2.0;
	const bool calibrated = kinectProjector->isCalibrated();
	const bool inverted = isInverted();
	double projMidX = xmid;
	if (calibrated) {
		projMidX = kinectProjector->kinectCoordToProjCoord(
			static_cast<float>(xmid),
			static_cast<float>(ymid),
			kinectProjector->getBasePlaneOffset().z).x;
	}

	double FishMassP1 = 0;
	double FishMassP2 = 0;
	for (size_t i = 0; i < fish.size(); i++)
	{
		const double size = fish[i].getSize();
		const double px = calibrated ? fish[i].getProjectorCoord().x : fish[i].getLocation().x;
		const bool isP1 = inverted ? (px > projMidX) : (px < projMidX);
		if (isP1)
		{
			FishMassP1 += size;
		}
		else
		{
			FishMassP2 += size;
		}
	}
	Player1Food += (FishMassP1 / 2000.0) * dtScale;
	Player2Food += (FishMassP2 / 2000.0) * dtScale;

	double NrabP1 = 0;
	double NrabP2 = 0;

	for (size_t i = 0; i < rabbits.size(); i++)
	{
		const double px = calibrated ? rabbits[i].getProjectorCoord().x : rabbits[i].getLocation().x;
		const bool isP1 = inverted ? (px > projMidX) : (px < projMidX);
		if (isP1)
		{
			NrabP1 += 1;
		}
		else
		{
			NrabP2 += 1;
		}
	}
	Player1Skins += (NrabP1 / 200.0) * dtScale;
	Player2Skins += (NrabP2 / 200.0) * dtScale;

	Player1Score = Player1Skins + Player1Food;
	Player2Score = Player2Skins + Player2Food;
}

static void drawScaledFontString(const ofTrueTypeFont& font, const std::string& text, float centerX, float baselineY, float maxWidth)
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

void CBoidGameController::PlayAndShowCountDown(float resultTime)
{
	int DeltaTime = GameSequenceTimings[CurrentGameSequence];
	int timeleft = std::max(0, DeltaTime - static_cast<int>(resultTime - LastTimeEvent));

	std::string timeString = ofToString(timeleft);
	const ofRectangle hudROI = getOrientedROI(projROI);
	const double sx = hudROI.x + hudROI.width * 0.5;
	const double sy = hudROI.y + 70.0;

	ofPushStyle();
	ofSetColor(255, 255, 255);
	drawScaledFontString(scoreFont, timeString, static_cast<float>(sx), static_cast<float>(sy), hudROI.width * 0.4f);
	ofPopStyle();
}

void CBoidGameController::DrawScoresOnFBO()
{
	ofPushStyle();
	ofSetColor(250, 250, 210);
	const ofRectangle hudROI = getOrientedROI(projROI);

	const int p1Food = static_cast<int>(Player1Food);
	const int p1Skins = static_cast<int>(Player1Skins);
	const int p2Food = static_cast<int>(Player2Food);
	const int p2Skins = static_cast<int>(Player2Skins);

	std::string P1ScoreStr =
		"Food: " + ofToString(p1Food) + "\n" +
		"Skins: " + ofToString(p1Skins) + "\n" +
		"Score: " + ofToString(p1Food + p1Skins);

	std::string P2ScoreStr =
		"Food: " + ofToString(p2Food) + "\n" +
		"Skins: " + ofToString(p2Skins) + "\n" +
		"Score: " + ofToString(p2Food + p2Skins);

	const float colMaxW = std::max(40.0f, hudROI.width * 0.42f);
	const float cp1 = hudROI.x + hudROI.width * 0.25f;
	const float cp2 = hudROI.x + hudROI.width * 0.75f;
	const float sy = hudROI.y + 70.0f;

	drawScaledFontString(scoreFontSmall, P1ScoreStr, cp1, sy, colMaxW);
	drawScaledFontString(scoreFontSmall, P2ScoreStr, cp2, sy, colMaxW);

	const double xmid = kinectROI.x + kinectROI.width * 0.5;
	const double ymid = kinectROI.y + kinectROI.height * 0.5;

	double projMidX = projROI.x + projROI.width * 0.5;
	if (kinectProjector && kinectProjector->isCalibrated()) {
		projMidX = kinectProjector->kinectCoordToProjCoord(
			static_cast<float>(xmid),
			static_cast<float>(ymid),
			kinectProjector->getBasePlaneOffset().z).x;
	}
	float orientedMidX = getOrientedX(static_cast<float>(projMidX));

	ofFill();
	ofSetColor(0, 255, 255);
	ofDrawRectangle(orientedMidX - 1.5f, hudROI.getMinY(), 3.0f, hudROI.getHeight());
	ofPopStyle();
}


void CBoidGameController::DrawFinalScoresOnFBO()
{
	DrawScoresOnFBO();

	ofPushStyle();
	ofSetColor(255, 255, 255);
	const ofRectangle hudROI = getOrientedROI(projROI);
	const int p1Int = static_cast<int>(Player1Food) + static_cast<int>(Player1Skins);
	const int p2Int = static_cast<int>(Player2Food) + static_cast<int>(Player2Skins);
	const float bannerY = hudROI.y + hudROI.height * 0.65f;
	if (p1Int == p2Int)
	{
		drawScaledFontString(scoreFont, "Draw!", hudROI.x + hudROI.width * 0.5f, bannerY, hudROI.width * 0.8f);
	}
	else
	{
		const float cp = (p1Int > p2Int)
			? (hudROI.x + hudROI.width * 0.25f)
			: (hudROI.x + hudROI.width * 0.75f);
		drawScaledFontString(scoreFont, "You won!", cp, bannerY, hudROI.width * 0.45f);
	}
	ofPopStyle();
}

void CBoidGameController::drawMainWindow(float x, float y, float width, float height) 
{
	BaseGameController::drawMainWindow(x, y, width, height);
	if (gui && guiInteractive) {
		gui->draw();
	}
}

void CBoidGameController::drawPreviewScene(float x, float y, float width, float height)
{
	if (vehiclesFboHasContent && fboVehicles.isAllocated()) {
		ofPushStyle();
		ofSetColor(255, 255, 255);
		fboVehicles.draw(x, y, width, height);
		ofPopStyle();
	}
}

void CBoidGameController::drawPreviewHUD(float x, float y, float width, float height)
{
	eGameState sequence = GameSequence[CurrentGameSequence];
	if (sequence == GAME_STATE_SHOWSPLASHSCREEN ||
		sequence == GAME_STATE_PLAYANDSHOWCOUNTDOWN ||
		sequence == GAME_STATE_SHOWFINALRESULT)
	{
		if (fboHUD.isAllocated()) {
			ofPushStyle();
			ofEnableAlphaBlending();
			ofSetColor(255, 255, 255);
			fboHUD.draw(x, y, width, height);
			ofPopStyle();
		}
	}
}

void CBoidGameController::drawScene()
{
	if (vehiclesFboHasContent && fboVehicles.isAllocated()) {
		ofPushStyle();
		ofEnableAlphaBlending();
		ofSetColor(255, 255, 255);
		fboVehicles.getTexture().draw(0, 0);
		ofPopStyle();
	}
}

void CBoidGameController::drawHUD()
{
	eGameState sequence = GameSequence[CurrentGameSequence];
	if (sequence == GAME_STATE_SHOWSPLASHSCREEN ||
		sequence == GAME_STATE_PLAYANDSHOWCOUNTDOWN ||
		sequence == GAME_STATE_SHOWFINALRESULT)
	{
		if (fboHUD.isAllocated()) {
			ofPushStyle();
			ofEnableAlphaBlending();
			ofSetColor(255, 255, 255);
			fboHUD.getTexture().draw(0, 0);
			ofPopStyle();
		}
	}
}


bool  CBoidGameController::InitiateGameSequence()
{
	eGameState sequence = GameSequence[CurrentGameSequence];

	if (sequence == GAME_STATE_SHOWSPLASHSCREEN)
	{
		clearAllAnimals();
		CreateSplashScreen();
		UpdateGUI();
	}
	else if (sequence == GAME_STATE_PLAYANDSHOWCOUNTDOWN)
	{
		clearAllAnimals();
		seekMotherModeActive = false;

		int nFish = 50;
		int nRabbit = 10;
		int nShark = 2;

		if (GameDifficulty == 0)
		{
			nFish = 5;
			nRabbit = 1;
			nShark = 0;
		}
		else if (GameDifficulty == 1)
		{
			nFish = 15;
			nRabbit = 3;
			nShark = 1;
		}
		else if (GameDifficulty == 2)
		{
			nFish = 30;
			nRabbit = 6;
			nShark = 2;
		}
		else if (GameDifficulty == 3)
		{
			nFish = 50;
			nRabbit = 10;
			nShark = 2;
		}


		for (int i = 0; i < nFish; i++)
			addNewFish();

		for (int i = 0; i < nRabbit; i++)
			addNewRabbit();

		for (int i = 0; i < nShark; i++)
			addNewShark();

		Player1Food = 0;
		Player2Food = 0;
		Player1Skins = 0;
		Player2Skins = 0;

		UpdateGUI();
	}
	else if (sequence == GAME_STATE_SHOWINTERMIDEATERESULT)
	{
		//
	}
	else if (sequence == GAME_STATE_SHOWFINALRESULT)
	{
		if (fboHUD.isAllocated()) {
			fboHUD.begin();
			ofClear(0, 0, 0, 0);
			DrawFinalScoresOnFBO();
			fboHUD.end();
		}
	}
	else if (sequence == GAME_STATE_IDLE)
	{
		clearAllAnimals();
		if (fboHUD.isAllocated()) {
			fboHUD.begin();
			ofClear(0, 0, 0, 0);
			fboHUD.end();
		}
		UpdateGUI();
	}

	LastTimeEvent = ofGetElapsedTimef();
	return true;
}


bool CBoidGameController::CreateSplashScreen()
{
	if (!fboHUD.isAllocated())
		return false;

	fboHUD.begin();
	ofPushStyle();
	ofClear(0, 0, 0, 0);

	double sW = splashScreen.getWidth();
	double sH = splashScreen.getHeight();
	if (sW == 0 || sH == 0)
	{
		ofPopStyle();
		fboHUD.end();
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

	ofSetColor(255, 255, 255);
	splashScreen.draw(xs, ys, sWn, sHn);
	ofPopStyle();
	fboHUD.end();
	return true;
}

bool CBoidGameController::StartGame(int difficulty)
{
	GameDifficulty = difficulty;
	if (GameSequence[CurrentGameSequence] != GAME_STATE_IDLE)
	{
		// Stop the game and clean up
		CurrentGameSequence = static_cast<int>(GameSequence.size()) - 1;
		clearAllAnimals();
		if (fboHUD.isAllocated()) {
			fboHUD.begin();
			ofClear(0, 0, 0, 0);
			fboHUD.end();
		}
		UpdateGUI();
		return false;
	}

	projROI = kinectProjector ? kinectProjector->getProjectorActiveROI() : ofRectangle(0, 0, projRes.x, projRes.y);
	
	CurrentGameSequence = 0;
	InitiateGameSequence();

	return true;
}

bool CBoidGameController::StartSeekMotherGame()
{
	if (seekMotherModeActive)
	{
		clearAllAnimals();
		if (fboHUD.isAllocated()) {
			fboHUD.begin();
			ofClear(0, 0, 0, 0);
			fboHUD.end();
		}
		UpdateGUI();
		return false;
	}
	if (GameSequence[CurrentGameSequence] != GAME_STATE_IDLE)
	{
		CurrentGameSequence = static_cast<int>(GameSequence.size()) - 1;
	}
	clearAllAnimals();
	if (fboHUD.isAllocated()) {
		fboHUD.begin();
		ofClear(0, 0, 0, 0);
		fboHUD.end();
	}
	projROI = kinectProjector ? kinectProjector->getProjectorActiveROI() : ofRectangle(0, 0, projRes.x, projRes.y);
	addMotherFish();
	addMotherRabbit();

	for (int i = 0; i < 20; i++)
		addNewFish();

	for (int i = 0; i < 10; i++)
		addNewRabbit();

	seekMotherModeActive = hasAnyVehicles();
	UpdateGUI();
	return seekMotherModeActive;
}

void CBoidGameController::setProjectorRes(ofVec2f& PR)
{
	projRes.x = std::max(1.0f, PR.x);
	projRes.y = std::max(1.0f, PR.y);
	projROI = ofRectangle(0, 0, projRes.x, projRes.y);

	fboVehicles.allocate(static_cast<int>(projRes.x), static_cast<int>(projRes.y), GL_RGBA);
	fboVehicles.begin();
	ofClear(0, 0, 0, 0);
	fboVehicles.end();

	fboHUD.allocate(static_cast<int>(projRes.x), static_cast<int>(projRes.y), GL_RGBA);
	fboHUD.begin();
	ofClear(0, 0, 0, 0);
	fboHUD.end();
}

void CBoidGameController::setKinectRes(ofVec2f& KR)
{
	kinectRes = KR;
}

void CBoidGameController::setKinectROI(ofRectangle &KROI)
{
	kinectROI = KROI;
	projROI = kinectProjector ? kinectProjector->getProjectorActiveROI() : ofRectangle(0, 0, projRes.x, projRes.y);
	for (auto& f : fish) {
		f.setBorders(kinectROI);
	}
	for (auto& r : rabbits) {
		r.setBorders(kinectROI);
	}
	for (auto& s : sharks) {
		s.setBorders(kinectROI);
	}
}

void CBoidGameController::setDebug(bool flag)
{
	debugOn = flag;
}

void CBoidGameController::SetupGameSequence()
{
	GameSequence.push_back(GAME_STATE_SHOWSPLASHSCREEN);
	GameSequenceTimings.push_back(5);

	GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	GameSequenceTimings.push_back(180);

	//GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	//GameSequenceTimings.push_back(30);

	//GameSequence.push_back(GAME_STATE_SHOWINTERMIDEATERESULT);
	//GameSequenceTimings.push_back(5);

	//GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	//GameSequenceTimings.push_back(60);

	//GameSequence.push_back(GAME_STATE_SHOWINTERMIDEATERESULT);
	//GameSequenceTimings.push_back(5);

	//GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	//GameSequenceTimings.push_back(20);

	//GameSequence.push_back(GAME_STATE_SHOWINTERMIDEATERESULT);
	//GameSequenceTimings.push_back(5);

	//GameSequence.push_back(GAME_STATE_PLAYANDSHOWCOUNTDOWN);
	//GameSequenceTimings.push_back(30);

	GameSequence.push_back(GAME_STATE_SHOWFINALRESULT);
	GameSequenceTimings.push_back(5);

	GameSequence.push_back(GAME_STATE_IDLE);
	GameSequenceTimings.push_back(-1); // Indefinite

	CurrentGameSequence = GameSequence.size()-1; // Set to IDLE by default
}

void CBoidGameController::addNewFish() {
	ofVec2f location;
	// Do not add fish at borders
	double W = kinectROI.getWidth() * 0.60;
	double H = kinectROI.getHeight() * 0.60;
	double X = kinectROI.getLeft() + 0.20 * kinectROI.getWidth();
	double Y = kinectROI.getTop() + 0.20 * kinectROI.getHeight();
	ofRectangle fishROI(X, Y, W, H);

	if (!setRandomVehicleLocation(fishROI, true, location)) {
		return;
	}
	auto f = Fish(kinectProjector, location, kinectROI, motherFish);
	f.setup();
	fish.push_back(f);
}

void CBoidGameController::addNewShark()
{
	ofVec2f location;
	// Do not add at borders
	double W = kinectROI.getWidth() * 0.60;
	double H = kinectROI.getHeight() * 0.60;
	double X = kinectROI.getLeft() + 0.20 * kinectROI.getWidth();
	double Y = kinectROI.getTop() + 0.20 * kinectROI.getHeight();
	ofRectangle ROI(X, Y, W, H);

	if (!setRandomVehicleLocation(ROI, true, location)) {
		return;
	}
	auto s = Shark(kinectProjector, location, kinectROI, motherFish);
	s.setup();
	sharks.push_back(s);
}

void CBoidGameController::addNewRabbit() {
	ofVec2f location;
	double W = kinectROI.getWidth() * 0.60;
	double H = kinectROI.getHeight() * 0.60;
	double X = kinectROI.getLeft() + 0.20 * kinectROI.getWidth();
	double Y = kinectROI.getTop() + 0.20 * kinectROI.getHeight();
	ofRectangle rabbitROI(X, Y, W, H);
	if (!setRandomVehicleLocation(rabbitROI, false, location)) {
		return;
	}
	auto r = Rabbit(kinectProjector, location, kinectROI, motherRabbit);
	r.setup();
	rabbits.push_back(r);
}

bool CBoidGameController::addMotherFish() {
	if (!kinectProjector) return false;
	int minborderDist = 40;
	ofRectangle internalBorders = kinectROI;
	if (kinectROI.width > minborderDist && kinectROI.height > minborderDist)
		internalBorders.scaleFromCenter((kinectROI.width - minborderDist) / kinectROI.width, (kinectROI.height - minborderDist) / kinectROI.height);

	// Try to set a location for the Fish mother outside of the water to be sure the fish cannot reach her without help
	ofVec2f location;
	if (!setRandomVehicleLocation(internalBorders, false, location)) {
		return false;
	}
	motherFish = location;

	// Set the mother Fish plateform location under the sea level
	motherFish.z = kinectProjector->elevationToKinectDepth(-10, motherFish.x, motherFish.y);
	for (auto & f : fish) {
		f.setMotherLocation(motherFish);
	}
	showMotherFish = true;
	return true;
}

bool CBoidGameController::addMotherRabbit() {
	if (!kinectProjector) return false;
	int minborderDist = 40;
	ofRectangle internalBorders = kinectROI;
	if (kinectROI.width > minborderDist && kinectROI.height > minborderDist)
		internalBorders.scaleFromCenter((kinectROI.width - minborderDist) / kinectROI.width, (kinectROI.height - minborderDist) / kinectROI.height);

	// Set a location for the Rabbits mother inside of the water to be sure the rabbits cannot reach her without help
	ofVec2f location;
	if (!setRandomVehicleLocation(internalBorders, true, location)) {
		return false;
	}
	motherRabbit = location;

	// Set the mother Rabbit plateform location over the sea level
	motherRabbit.z = kinectProjector->elevationToKinectDepth(10, motherRabbit.x, motherRabbit.y);

	for (auto & r : rabbits) {
		r.setMotherLocation(motherRabbit);
	}
	showMotherRabbit = true;
	return true;
}

bool CBoidGameController::setRandomVehicleLocation(ofRectangle area, bool liveInWater, ofVec2f & location) {
	if (!kinectProjector) return false;
	bool okwater = false;
	int count = 0;
	int maxCount = 100;
	while (!okwater && count < maxCount) {
		count++;
		float x = ofRandom(area.getLeft(), area.getRight());
		float y = ofRandom(area.getTop(), area.getBottom());
		float elev = kinectProjector->elevationAtKinectCoord(x, y);
		if (elev <= -900.0f) {
			continue; // Skip invalid Kinect depth holes
		}
		bool insideWater = elev < 0.0f;
		if ((insideWater && liveInWater) || (!insideWater && !liveInWater)) {
			location = ofVec2f(x, y);
			okwater = true;
		}
	}
	return okwater;
}

void CBoidGameController::drawVehicles()
{
	//fboVehicles.begin();
	//ofClear(255, 255, 255, 0);
	if (showMotherFish)
		drawMotherFish();
	if (showMotherRabbit)
		drawMotherRabbit();
	for (auto & f : fish) {
		f.draw();
	}
	for (auto & r : rabbits) {
		r.draw();
	}
	for (auto & s : sharks) {
		s.draw();
	}
	//fboVehicles.end();
}


void CBoidGameController::drawMotherFish()
{
	if (!kinectProjector) return;
	// Mother fish scale
	float sc = 10;
	float tailSize = 1 * sc;
	float fishLength = 2 * sc;
	float fishHead = tailSize;
	float tailangle = 0;

	ofPushStyle();
	ofPushMatrix();
	ofTranslate(kinectProjector->kinectCoordToProjCoord(motherFish.x, motherFish.y, motherFish.z));
	if (isInverted())
	{
		ofRotateDeg(180.0f);
	}
	ofTranslate(tailSize, 0);

	ofFill();
	ofSetColor(ofColor::blueSteel);
	ofDrawCircle(-0.5*sc, 0, motherPlatformSize);

	ofFill();
	ofSetColor(255);
	ofPolyline fish;
	fish.curveTo(ofPoint(-fishLength - tailSize*cos(tailangle + 0.8), tailSize*sin(tailangle + 0.8)));
	fish.curveTo(ofPoint(-fishLength - tailSize*cos(tailangle + 0.8), tailSize*sin(tailangle + 0.8)));
	fish.curveTo(ofPoint(-fishLength, 0));
	fish.curveTo(ofPoint(0, -fishHead));
	fish.curveTo(ofPoint(fishHead, 0));
	fish.curveTo(ofPoint(0, fishHead));
	fish.curveTo(ofPoint(-fishLength, 0));
	fish.curveTo(ofPoint(-fishLength - tailSize*cos(tailangle - 0.8), tailSize*sin(tailangle - 0.8)));
	fish.curveTo(ofPoint(-fishLength - tailSize*cos(tailangle - 0.8), tailSize*sin(tailangle - 0.8)));
	fish.close();
	ofSetLineWidth(ofIsGLProgrammableRenderer() ? 1.0f : 2.0f);
	ofBeginShape();
	for (const auto& pt : fish.getVertices()) {
		ofVertex(pt.x, pt.y);
	}
	ofEndShape(true);
	fish.draw();
	ofSetColor(255);
	ofDrawCircle(0, 0, 5);
	ofPopMatrix();
	ofPopStyle();
}

void CBoidGameController::drawMotherRabbit()
{
	if (!kinectProjector) return;
	float sc = 2; // MotherRabbit scale
	ofPushStyle();
	ofPushMatrix();
	ofTranslate(kinectProjector->kinectCoordToProjCoord(motherRabbit.x, motherRabbit.y, motherRabbit.z));
	if (isInverted())
	{
		ofRotateDeg(180.0f);
	}
	ofTranslate(5 * sc, 0);

	ofFill();
	ofSetColor(ofColor::green);
	ofDrawCircle(-5 * sc, 0, motherPlatformSize);

	ofFill();
	ofSetLineWidth(1.0);
	ofPath body;
	body.curveTo(ofPoint(-2 * sc, 5.5*sc));
	body.curveTo(ofPoint(-2 * sc, 5.5*sc));
	body.curveTo(ofPoint(-9 * sc, 7.5*sc));
	body.curveTo(ofPoint(-17 * sc, 0 * sc));
	body.curveTo(ofPoint(-9 * sc, -7.5*sc));
	body.curveTo(ofPoint(-2 * sc, -5.5*sc));
	body.curveTo(ofPoint(4 * sc, 0 * sc));
	body.curveTo(ofPoint(4 * sc, 0 * sc));
	body.close();
	body.setFillColor(0);
	body.draw();

	ofSetColor(255);
	ofDrawCircle(-19 * sc, 0, 2 * sc);

	ofPath head;
	head.curveTo(ofPoint(0, 1.5*sc));
	head.curveTo(ofPoint(0, 1.5*sc));
	head.curveTo(ofPoint(-3 * sc, 1.5*sc));
	head.curveTo(ofPoint(-9 * sc, 3.5*sc));
	head.curveTo(ofPoint(0, 5.5*sc));
	head.curveTo(ofPoint(8 * sc, 0));
	head.curveTo(ofPoint(0, -5.5*sc));
	head.curveTo(ofPoint(-9 * sc, -3.5*sc));
	head.curveTo(ofPoint(-3 * sc, -1.5*sc));
	head.curveTo(ofPoint(0, -1.5*sc));
	head.curveTo(ofPoint(0, -1.5*sc));
	head.close();
	head.setFillColor(255);
	head.draw();

	ofSetColor(0);
	ofDrawCircle(8.5*sc, 0, 1 * sc);

	ofPopMatrix();
	ofPopStyle();
}

void CBoidGameController::setupGui() {
	delete gui;
	gui = nullptr;
	gui = new ofxDatGui();
	//	auto animalGame = gui->addFolder("Animal Game", ofColor::greenYellow);

	//animalGame->addSlider("# of fish", 0, 10, fish.size())->setPrecision(0);
	//animalGame->addSlider("# of rabbits", 0, 10, rabbits.size())->setPrecision(0);
	//animalGame->addToggle("Mother fish", showMotherFish);
	//animalGame->addToggle("Mother rabbit", showMotherRabbit);
	//animalGame->addButton("Remove all animals");

//	gui->addButton("Start Sandimal game");
//	gui->addButton("Start Seek Mother game");

	gui->addSlider("# of fish", 0, 200, fish.size())->setPrecision(0);
	gui->addSlider("# of rabbits", 0, 50, rabbits.size())->setPrecision(0);
	gui->addSlider("# of sharks", 0, 10, sharks.size())->setPrecision(0);
	gui->addToggle("Mother fish", showMotherFish);
	gui->addToggle("Mother rabbit", showMotherRabbit);
	gui->addToggle("Draw flipped", doFlippedDrawing);
	gui->addButton("Remove all animals");

	gui->addHeader(":: Games ::", false);

	gui->onButtonEvent(this, &CBoidGameController::onButtonEvent);
	gui->onToggleEvent(this, &CBoidGameController::onToggleEvent);
	gui->onSliderEvent(this, &CBoidGameController::onSliderEvent);
	gui->setLabelAlignment(ofxDatGuiAlignment::CENTER);

	gui->setPosition(ofxDatGuiAnchor::BOTTOM_RIGHT); // You have to do it at the end
	gui->setAutoDraw(false); // troubles with multiple windows drawings on Windows

//	std::cout << "GUI size " << gui->getWidth() << " x " << gui->getHeight() << std::endl;
}

bool CBoidGameController::hasAnyVehicles() const
{
	return !fish.empty() || !rabbits.empty() || !sharks.empty() || showMotherFish || showMotherRabbit;
}

void CBoidGameController::clearAllAnimals()
{
	fish.clear();
	rabbits.clear();
	sharks.clear();
	dangerBOIDS.clear();
	showMotherFish = false;
	showMotherRabbit = false;
	seekMotherModeActive = false;
	if (fboVehicles.isAllocated()) {
		fboVehicles.begin();
		ofClear(0, 0, 0, 0);
		fboVehicles.end();
	}
	vehiclesFboHasContent = false;
}

void CBoidGameController::UpdateGUI()
{
	if (!gui) return;
	gui->getSlider("# of fish")->setValue(fish.size());
	gui->getSlider("# of rabbits")->setValue(rabbits.size());
	gui->getSlider("# of sharks")->setValue(sharks.size());
	gui->getToggle("Mother fish")->setChecked(showMotherFish);
	gui->getToggle("Mother rabbit")->setChecked(showMotherRabbit);
	gui->getToggle("Draw flipped")->setChecked(doFlippedDrawing);
}

bool CBoidGameController::isTimedGameIdle() const
{
	return GameSequence[CurrentGameSequence] == GAME_STATE_IDLE;
}

bool CBoidGameController::isIdle()
{
	return isTimedGameIdle() && !hasAnyVehicles();
}

void CBoidGameController::onButtonEvent(ofxDatGuiButtonEvent e) {
	if (e.target->is("Remove all animals")) {
		clearAllAnimals();
		UpdateGUI();
	}
}

void CBoidGameController::onToggleEvent(ofxDatGuiToggleEvent e) {
	if (e.target->is("Mother fish")) {
		if (e.checked) {
			if (!addMotherFish())
				e.target->setChecked(false);
		}
		else {
			showMotherFish = false;
			for (auto& f : fish) {
				f.resetMother();
			}
			updateSeekMotherModeState();
		}
	}
	else if (e.target->is("Mother rabbit")) {
		if (e.checked) {
			if (!addMotherRabbit())
				e.target->setChecked(false);
		}
		else {
			showMotherRabbit = false;
			for (auto& r : rabbits) {
				r.resetMother();
			}
			updateSeekMotherModeState();
		}
	}
	else if (e.target->is("Draw flipped")) {
		doFlippedDrawing = e.checked;
	}
}

void CBoidGameController::updateSeekMotherModeState() {
	if (seekMotherModeActive && !hasAnyVehicles()) {
		seekMotherModeActive = false;
	}
}

void CBoidGameController::onSliderEvent(ofxDatGuiSliderEvent e) {
	const int targetCount = std::max(0, static_cast<int>(std::lround(e.value)));
	bool spawnFailed = false;
	if (e.target->is("# of fish")) {
		while (targetCount > static_cast<int>(fish.size())) {
			const size_t before = fish.size();
			addNewFish();
			if (fish.size() == before) {
				spawnFailed = true;
				break;
			}
		}
		while (targetCount < static_cast<int>(fish.size())) {
			fish.pop_back();
		}
	}
	else if (e.target->is("# of rabbits")) {
		while (targetCount > static_cast<int>(rabbits.size())) {
			const size_t before = rabbits.size();
			addNewRabbit();
			if (rabbits.size() == before) {
				spawnFailed = true;
				break;
			}
		}
		while (targetCount < static_cast<int>(rabbits.size())) {
			rabbits.pop_back();
		}
	}
	else if (e.target->is("# of sharks")) {
		while (targetCount > static_cast<int>(sharks.size())) {
			const size_t before = sharks.size();
			addNewShark();
			if (sharks.size() == before) {
				spawnFailed = true;
				break;
			}
		}
		while (targetCount < static_cast<int>(sharks.size())) {
			sharks.pop_back();
		}
		if (sharks.empty()) {
			dangerBOIDS.clear();
		}
	}
	if (spawnFailed) {
		UpdateGUI();
	}
	updateSeekMotherModeState();
}
