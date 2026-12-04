/***********************************************************************
KinectProjector - KinectProjector takes care of the spatial conversion
between the various coordinate systems, control the kinectgrabber and
perform the calibration of the kinect and projector.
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
with the Magic Sand; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/

#include "KinectProjector.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

using namespace ofxCSG;

KinectProjector::KinectProjector(std::shared_ptr<ofAppBaseWindow> const& p)
:secondScreenFound(false),
kinectOpened(false),
kinectStalled(false),
newFrameReceived(false),
lastKinectOpenTry(0.0f),
ROIcalibrated(false),
projKinectCalibrated(false),
calibrationFromXml(false),
projKinectCalibrationUpdated(false),
basePlaneComputed(false),
loadedBasePlaneComputed(false),
basePlaneUpdated(false),
imageStabilized(false),
waitingForFlattenSand(false),
waitingForHighPlaneConfirm(false),
drawKinectView(false),
drawKinectColorView(true),
calibrationState(CALIBRATION_STATE_FULL_AUTO_CALIBRATION),
ROICalibState(ROI_CALIBRATION_STATE_DONE),
autoCalibState(AUTOCALIB_STATE_DONE),
fullCalibState(FULL_CALIBRATION_STATE_DONE),
applicationState(APPLICATION_STATE_SETUP),
projWindow(p),
spatialFiltering(true),
followBigChanges(false),
numAveragingSlots(15),
doInpainting(false),
doFullFrameFiltering(false),
fpsKinectText(nullptr),
gradFieldcols(0),
gradFieldrows(0),
gradFieldResolution(10),
arrowLength(25.0f),
fishInd(-1),
threshold(0.0f),
doShowROIonProjector(false),
projFboHasContent(true),
projSetupWhiteDrawn(true),
mainFboHasContent(false),
maxOffset(0.0f),
maxOffsetSafeRange(50.0f),
maxOffsetBack(0.0f),
currentCalibPts(0),
trials(0),
totalPointTrials(0),
upframe(false),
TemporalFrameCounter(0),
TemporalFilteringType(1),
chessboardSize(300),
chessboardX(5),
chessboardY(4),
displayGui(false),
suppressGuiEvents(false),
gui(nullptr),
StatusGUI(nullptr),
isInverted(false),
DumpDebugFiles(false),
DebugFileOutDir("DebugFiles/")
{
}

KinectProjector::~KinectProjector()
{
	ofRemoveListener(ofEvents().exit, this, &KinectProjector::exit);
	if (confirmModal) {
		confirmModal->hide();
		confirmModal->removeListener();
	}
	if (calibModal) {
		calibModal->hide();
		calibModal->removeListener();
	}
	if (alertModal) {
		alertModal->hide();
		alertModal->removeListener();
	}
	delete gui;
	gui = nullptr;
	delete StatusGUI;
	StatusGUI = nullptr;
	fpsKinectText = nullptr;
}

void KinectProjector::setup(bool sdisplayGui)
{
	applicationState = APPLICATION_STATE_SETUP;

	ofAddListener(ofEvents().exit, this, &KinectProjector::exit);

	// instantiate the modal windows //
    modalTheme = make_shared<ofxModalThemeProjKinect>();
    confirmModal = make_shared<ofxModalConfirm>();
    confirmModal->setTheme(modalTheme);
    confirmModal->addListener(this, &KinectProjector::onConfirmModalEvent);
    confirmModal->setButtonLabel("Ok");
    
    calibModal = make_shared<ofxModalAlert>();
    calibModal->setTheme(modalTheme);
    calibModal->addListener(this, &KinectProjector::onCalibModalEvent);
    calibModal->setButtonLabel("Cancel");

    alertModal = make_shared<ofxModalAlert>();
    alertModal->setTheme(modalTheme);
    alertModal->setButtonLabel("Ok");
        
	displayGui = sdisplayGui;

    // calibration chessboard config
	chessboardSize = 300;
	chessboardX = 5;
    chessboardY = 4;
    
    // 	Gradient Field
	gradFieldResolution = 10;
    arrowLength = 25;
	
    // Setup default base plane
	basePlaneNormalBack = ofVec3f(0,0,1); // This is our default baseplane normal
	basePlaneOffsetBack= ofVec3f(0,0,870); // This is our default baseplane offset
    basePlaneNormal = basePlaneNormalBack;
    basePlaneOffset = basePlaneOffsetBack;
    basePlaneEq=getPlaneEquation(basePlaneOffset,basePlaneNormal);
    maxOffsetBack = basePlaneOffset.z-300;
    maxOffset = maxOffsetBack;
    maxOffsetSafeRange = 50; // Range above the autocalib measured max offset

    // kinectgrabber: start & default setup
	kinectOpened = kinectgrabber.setup();
	lastKinectOpenTry = ofGetElapsedTimef(); 
	if (!kinectOpened)
	{
		// If the kinect is not found and opened (which happens very often on Windows 10) then just go with default values for the Kinect
		ofLogVerbose("KinectProjector") << "KinectProjector.setup(): Kinect not found - trying again later";
	}

	doInpainting = false;
	doFullFrameFiltering = false;
	spatialFiltering = true;
    followBigChanges = false;
    numAveragingSlots = 15;
	TemporalFrameCounter = 0;
    
    // Get projector and kinect width & height
    projRes = projWindow
        ? ofVec2f(std::max(1, projWindow->getWidth()), std::max(1, projWindow->getHeight()))
        : ofVec2f(800.0f, 600.0f);
    kinectRes = kinectgrabber.getKinectSize();
	kinectROI = ofRectangle(0, 0, kinectRes.x, kinectRes.y);
	ofLogVerbose("KinectProjector") << "KinectProjector.setup(): kinectROI " << kinectROI;

    // Initialize the fbos and images
    FilteredDepthImage.allocate(kinectRes.x, kinectRes.y);
    kinectColorImage.allocate(kinectRes.x, kinectRes.y);
    thresholdedImage.allocate(kinectRes.x, kinectRes.y);
    
	kpt = std::make_unique<ofxKinectProjectorToolkit>(projRes, kinectRes);

	// Try to detect and load saved calibration from XML if available
	if (kpt->loadCalibration("settings/calibration.xml"))
	{
		ofLogVerbose("KinectProjector") << "KinectProjector.setup(): Previous calibration loaded from XML";
		kinectProjMatrix = kpt->getProjectionMatrix();
		projKinectCalibrated = true;
		projKinectCalibrationUpdated = true;
		calibrationFromXml = true;
	}

	// Try to load saved ROI, baseplane, and filter settings from XML if available
	if (loadSettings())
	{
		ofLogVerbose("KinectProjector") << "KinectProjector.setup(): Previous settings loaded from XML";
		applyLoadedSettings();
	}

	// finish kinectgrabber setup and start the grabber
	kinectgrabber.setInPainting(doInpainting);
    kinectgrabber.setupFramefilter(gradFieldResolution, maxOffset, kinectROI, spatialFiltering, followBigChanges, numAveragingSlots);
	if (doFullFrameFiltering)
	{
		kinectgrabber.setFullFrameFiltering(true, kinectROI);
	}
    kinectWorldMatrix = kinectgrabber.getWorldMatrix();
    ofLogVerbose("KinectProjector") << "KinectProjector.setup(): kinectWorldMatrix: " << kinectWorldMatrix ;
    
    // Setup gradient field
    setupGradientField();
    
    fboProjWindow.allocate(projRes.x, projRes.y, GL_RGBA);
    fboProjWindow.begin();
    ofClear(255, 255, 255, 255); // Set to white in setup mode
    fboProjWindow.end();
    
    fboMainWindow.allocate(kinectRes.x, kinectRes.y, GL_RGBA);
    fboMainWindow.begin();
    ofClear(255, 255, 255, 0);
    fboMainWindow.end();

    if (displayGui)
        setupGui();

    kinectgrabber.start(); // Start the acquisition

	updateStatusGUI();
}

void KinectProjector::exit(ofEventArgs& e)
{
	if (ROIcalibrated)
	{
		if (saveSettings())
		{
			ofLogVerbose("KinectProjector") << "exit(): Settings saved ";
		}
		else {
			ofLogVerbose("KinectProjector") << "exit(): Settings could not be saved ";
		}
	}
}

void KinectProjector::setupGradientField(){
    gradFieldcols = kinectRes.x / gradFieldResolution;
    gradFieldrows = kinectRes.y / gradFieldResolution;
    
    gradField.assign(gradFieldcols * gradFieldrows, ofVec2f(0));
}

void KinectProjector::setGradFieldResolution(int sgradFieldResolution){
    gradFieldResolution = std::max(1, sgradFieldResolution);
    setupGradientField();
    kinectgrabber.performInThread([res = this->gradFieldResolution](KinectGrabber & kg) {
        kg.setGradFieldResolution(res);
    });
}

// For some reason this call eats milliseconds - so it should only be called when something is changed
// else it would be convenient just to call it in every update
void KinectProjector::updateStatusGUI()
{
	if (gui)
	{
		if (auto* startBtn = gui->getButton("Start Application"))
		{
			startBtn->setLabel(applicationState == APPLICATION_STATE_RUNNING ? "STOP / SETUP" : "RUN!");
		}
		suppressGuiEvents = true;
		if (auto* t = gui->getToggle("Inverted")) t->setChecked(isInverted);
		if (auto* t = gui->getToggle("Spatial filtering")) t->setChecked(spatialFiltering);
		if (auto* t = gui->getToggle("Quick reaction")) t->setChecked(followBigChanges);
		if (auto* t = gui->getToggle("Inpaint outliers")) t->setChecked(doInpainting);
		if (auto* t = gui->getToggle("Full Frame Filtering")) t->setChecked(doFullFrameFiltering);
		if (auto* avgSlider = gui->getSlider("Averaging"))
		{
			if (static_cast<int>(std::lround(avgSlider->getValue())) != numAveragingSlots)
			{
				avgSlider->setValue(numAveragingSlots);
			}
		}
		suppressGuiEvents = false;
	}

	if (!StatusGUI)
		return;

	auto setStatusLabel = [this](const std::string& name, const std::string& text, const ofColor& col) {
		if (auto* lbl = StatusGUI->getLabel(name)) {
			lbl->setLabel(text);
			lbl->setLabelColor(col);
		}
	};

	if (kinectStalled)
	{
		setStatusLabel("Kinect Status", "Kinect stalled (retrying USB)", ofColor(255, 165, 0));
	}
	else if (!kinectOpened)
	{
		setStatusLabel("Kinect Status", "Kinect not found", ofColor(255, 0, 0));
	}
	else
	{
		setStatusLabel("Kinect Status", "Kinect running", ofColor(0, 255, 0));
	}

	if (ROIcalibrated)
	{
		setStatusLabel("ROI Status", "ROI defined", ofColor(0, 255, 0));
	}
	else
	{
		setStatusLabel("ROI Status", "ROI not defined", ofColor(255, 0, 0));
	}

	if (basePlaneComputed)
	{
		setStatusLabel("Baseplane Status", "Baseplane found", ofColor(0, 255, 0));
	}
	else
	{
		setStatusLabel("Baseplane Status", "Baseplane not found", ofColor(255, 0, 0));
	}

	if (projKinectCalibrated)
	{
		if (calibrationFromXml)
		{
			setStatusLabel("Calibration Status", "Projector/Kinect xml calibration", ofColor(255, 140, 0));
		}
		else
		{
			setStatusLabel("Calibration Status", "Projector/Kinect calibrated", ofColor(0, 255, 0));
		}
	}
	else
	{
		setStatusLabel("Calibration Status", "Projector/Kinect not calibrated", ofColor(255, 0, 0));
	}

	setStatusLabel("Projector Status", "Projector " + ofToString(projRes.x) + " x " + ofToString(projRes.y), ofColor(255, 255, 255));

	std::string AppStatus = "Setup";
	if (applicationState == APPLICATION_STATE_CALIBRATING)
		AppStatus = "Calibrating";
	else if (applicationState == APPLICATION_STATE_RUNNING)
		AppStatus = "Running";

	setStatusLabel("Application Status", "Application state: " + AppStatus, ofColor(255, 255, 0));
	setStatusLabel("Calibration Step", "Calibration Step: " + (calibrationText.empty() ? std::string("Idle") : calibrationText), ofColor(0, 255, 255));
}

void KinectProjector::update()
{
    // Clear updated state variables
    basePlaneUpdated = false;
//    ROIUpdated = false;
    projKinectCalibrationUpdated = false;
    newFrameReceived = false;

	// Sync Kinect connection/watchdog state from grabber thread
	bool currentOpened = kinectgrabber.isKinectOpened();
	bool currentStalled = kinectgrabber.isKinectStalled();
	if (currentOpened != kinectOpened || currentStalled != kinectStalled)
	{
		bool justOpened = currentOpened && !kinectOpened;
		bool lostDuringCalib = (!currentOpened || currentStalled) && (applicationState == APPLICATION_STATE_CALIBRATING);
		kinectOpened = currentOpened;
		kinectStalled = currentStalled;

		if (lostDuringCalib)
		{
			abortCalibration("Kinect connection lost during calibration");
			showAlertModal("Calibration aborted", "Kinect sensor disconnected or stalled during calibration. Please check USB connection and try again.");
		}

		if (justOpened)
		{
			ofLogVerbose("KinectProjector") << "KinectProjector.update(): A Kinect was opened ";
			kinectRes = kinectgrabber.getKinectSize();
			if (!ROIcalibrated)
			{
				kinectROI = ofRectangle(0, 0, kinectRes.x, kinectRes.y);
			}
			else
			{
				CheckAndNormalizeKinectROI();
			}
			kinectWorldMatrix = kinectgrabber.getWorldMatrix();
			projKinectCalibrationUpdated = true;
			ofLogVerbose("KinectProjector") << "KinectProjector.update(): kinectROI " << kinectROI;
			ofLogVerbose("KinectProjector") << "KinectProjector.update(): kinectWorldMatrix: " << kinectWorldMatrix;

			kinectgrabber.performInThread([roi = this->kinectROI, sf = this->spatialFiltering, fbc = this->followBigChanges, nas = this->numAveragingSlots, gfr = this->gradFieldResolution, mo = this->maxOffset, inp = this->doInpainting, ff = this->doFullFrameFiltering](KinectGrabber & kg) {
				kg.setInPainting(inp);
				kg.setupFramefilter(gfr, mo, roi, sf, fbc, nas);
				if (ff) {
					kg.setFullFrameFiltering(true, roi);
				}
			});
		}
		updateStatusGUI();
	}

	if (displayGui && !ofxModal::visible())
	{
		if (gui)
			gui->update();
		if (StatusGUI)
			StatusGUI->update();
	}

	kinectgrabber.setColorEnabled(applicationState == APPLICATION_STATE_CALIBRATING || drawKinectColorView);

    // Get unified frame bundle from kinect grabber (drain stale queued frames)
    KinectFrame latestFrame;
    bool gotFrame = false;
    if (kinectOpened) {
        while (kinectgrabber.frames.tryReceive(latestFrame)) {
            kinectgrabber.decStoredframes();
            gotFrame = true;
        }
    }

    if (gotFrame) 
	{
		newFrameReceived = true;
		fpsKinect.newFrame();
		if (displayGui && fpsKinectText)
			fpsKinectText->setText(ofToString(fpsKinect.getFps(), 2));

		const size_t expectedPixels = static_cast<size_t>(kinectRes.x) * static_cast<size_t>(kinectRes.y);
		if (latestFrame.filtered.isAllocated() && latestFrame.filtered.size() >= expectedPixels) {
			FilteredDepthImage.setFromPixels(latestFrame.filtered.getData(), kinectRes.x, kinectRes.y);
			FilteredDepthImage.updateTexture();
		}
        
        if (latestFrame.hasColor && latestFrame.colored.isAllocated()) 
		{
            kinectColorImage.setFromPixels(latestFrame.colored);
		
			if (applicationState == APPLICATION_STATE_CALIBRATING && !waitingForFlattenSand && !waitingForHighPlaneConfirm &&
			    (calibrationState == CALIBRATION_STATE_PROJ_KINECT_AUTO_CALIBRATION ||
			     (calibrationState == CALIBRATION_STATE_FULL_AUTO_CALIBRATION && fullCalibState == FULL_CALIBRATION_STATE_AUTOCALIB)) &&
			    autoCalibState == AUTOCALIB_STATE_NEXT_POINT)
			{
				if (TemporalFilteringType == 0)
					TemporalFrameFilter.NewFrame(kinectColorImage.getPixels().getData(), kinectColorImage.width, kinectColorImage.height);
				else if (TemporalFilteringType == 1)
					TemporalFrameFilter.NewColFrame(kinectColorImage.getPixels().getData(), kinectColorImage.width, kinectColorImage.height);
			}
		}

        if (!latestFrame.gradient.empty())
        {
            gradField = std::move(latestFrame.gradient);
        }
        
        // Is the depth image stabilized
        imageStabilized = kinectgrabber.isImageStabilized();
        
        // Are we calibrating ?
        if (applicationState == APPLICATION_STATE_CALIBRATING && !waitingForFlattenSand && !waitingForHighPlaneConfirm) 
		{
            updateCalibration();
        } 
		else 
		{
            if (drawKinectView || drawKinectColorView)
			{
				fboMainWindow.begin();
				ofPushStyle();
				ofSetColor(255, 255, 255);
				if (drawKinectColorView)
				{
					kinectColorImage.updateTexture();
					kinectColorImage.draw(0, 0);
				}
				else
				{
					FilteredDepthImage.draw(0, 0);
				}
				ofNoFill();
				
				if (ROIcalibrated)
				{
					ofSetColor(0, 0, 255);
					ofDrawRectangle(kinectROI);
				}

				ofSetColor(255, 0, 0);
				ofDrawRectangle(1, 1, kinectRes.x-1, kinectRes.y-1);
		
				if (calibrationState == CALIBRATION_STATE_ROI_MANUAL_DETERMINATION && ROICalibState == ROI_CALIBRATION_STATE_INIT)
				{
					int xmin = std::min((int)ROIStartPoint.x, (int)ROICurrentPoint.x);
					int xmax = std::max((int)ROIStartPoint.x, (int)ROICurrentPoint.x);
					int ymin = std::min((int)ROIStartPoint.y, (int)ROICurrentPoint.y);
					int ymax = std::max((int)ROIStartPoint.y, (int)ROICurrentPoint.y);

					if (xmin >= 0) // Start point has been set
					{
						ofSetColor(0, 255, 0);
						ofRectangle tempRect(xmin, ymin, xmax - xmin, ymax - ymin);
						ofDrawRectangle(tempRect);
					}
				}
				ofPopStyle();
				fboMainWindow.end();
				mainFboHasContent = true;
			} 
			else if (mainFboHasContent)
			{
				fboMainWindow.begin();
                ofClear(0, 0, 0, 0);
				fboMainWindow.end();
				mainFboHasContent = false;
            }
        }
    }
    else if ((!kinectOpened || kinectStalled) && displayGui && fpsKinectText && fpsKinectText->getText() != "0.00")
    {
        fpsKinectText->setText("0.00");
    }

	if (applicationState == APPLICATION_STATE_CALIBRATING)
	{
		projFboHasContent = true;
		projSetupWhiteDrawn = false;
	}
	else if (doShowROIonProjector && ROIcalibrated && projKinectCalibrated && kinectOpened)
	{
		if (gotFrame || !projFboHasContent)
		{
			auto drawThickQuad = [](const ofVec2f& p0, const ofVec2f& p1, const ofVec2f& p2, const ofVec2f& p3, float thickness) {
				ofSetLineWidth(ofIsGLProgrammableRenderer() ? 1.0f : thickness);
				ofDrawLine(p0, p1);
				ofDrawLine(p1, p2);
				ofDrawLine(p2, p3);
				ofDrawLine(p3, p0);
			};
			fboProjWindow.begin();
			ofPushStyle();
			ofClear(0, 0, 0, 0);
			ofFill();

			// Draw 4-corner ROI quad projected at the live sand surface
			const ofVec2f liveUL = kinectCoordToProjCoord(kinectROI.getMinX(), kinectROI.getMinY());
			const ofVec2f liveUR = kinectCoordToProjCoord(kinectROI.getMaxX() - 1, kinectROI.getMinY());
			const ofVec2f liveLR = kinectCoordToProjCoord(kinectROI.getMaxX() - 1, kinectROI.getMaxY() - 1);
			const ofVec2f liveLL = kinectCoordToProjCoord(kinectROI.getMinX(), kinectROI.getMaxY() - 1);

			ofSetColor(255, 0, 0);
			drawThickQuad(liveUL, liveUR, liveLR, liveLL, 4.0f);

			// Draw 4-corner ROI quad projected at the sea level base plane
			const ofVec2f baseUL = kinectCoordToProjCoord(kinectROI.getMinX(), kinectROI.getMinY(), basePlaneOffset.z);
			const ofVec2f baseUR = kinectCoordToProjCoord(kinectROI.getMaxX(), kinectROI.getMinY(), basePlaneOffset.z);
			const ofVec2f baseLR = kinectCoordToProjCoord(kinectROI.getMaxX(), kinectROI.getMaxY(), basePlaneOffset.z);
			const ofVec2f baseLL = kinectCoordToProjCoord(kinectROI.getMinX(), kinectROI.getMaxY(), basePlaneOffset.z);

			ofSetColor(0, 255, 0);
			drawThickQuad(baseUL, baseUR, baseLR, baseLL, 4.0f);

			ofSetColor(255, 0, 255);
			ofDrawCircle(baseUL, 4.0f);
			ofPopStyle();
			fboProjWindow.end();
			projFboHasContent = true;
			projSetupWhiteDrawn = false;
		}
	}
	else if (applicationState == APPLICATION_STATE_SETUP)
	{
		if (!projSetupWhiteDrawn) {
			fboProjWindow.begin();
			ofClear(255, 255, 255, 255); // Set to white in setup mode
			fboProjWindow.end();
			projSetupWhiteDrawn = true;
		}
		projFboHasContent = true;
	}
	else if (projFboHasContent)
	{
		fboProjWindow.begin();
		ofClear(0, 0, 0, 0);
		fboProjWindow.end();
		projFboHasContent = false;
		projSetupWhiteDrawn = false;
	}
}

bool KinectProjector::isMouseOverGui(int x, int y) const
{
	if (!displayGui) return false;
	auto pointInGui = [x, y](ofxDatGui* panel) {
		if (!panel) return false;
		const ofPoint pos = panel->getPosition();
		return x >= pos.x && x <= pos.x + panel->getWidth() &&
		       y >= pos.y && y <= pos.y + panel->getHeight();
	};
	return pointInGui(gui) || pointInGui(StatusGUI);
}

void KinectProjector::mousePressed(int x, int y, int button)
{
	if (calibrationState == CALIBRATION_STATE_ROI_MANUAL_DETERMINATION && ROICalibState == ROI_CALIBRATION_STATE_INIT)
	{
		if (button == 2)
		{
			ROICalibState = ROI_CALIBRATION_STATE_DONE;
			ROIStartPoint.set(-1, -1);
			calibrationText = "Manual ROI cancelled";
			updateStatusGUI();
			return;
		}
		if (button != 0)
		{
			return;
		}
		ROIStartPoint.x = x;
		ROIStartPoint.y = y;
		ROICurrentPoint.x = x;
		ROICurrentPoint.y = y;
	}
	else if (button == 0 && kinectOpened && drawKinectView)
	{
		const int kw = static_cast<int>(kinectRes.x);
		const int kh = static_cast<int>(kinectRes.y);
		if (x >= 0 && x < kw && y >= 0 && y < kh)
		{
			const size_t ind = static_cast<size_t>(y) * static_cast<size_t>(kw) + static_cast<size_t>(x);
			const auto& px = FilteredDepthImage.getFloatPixelsRef();
			if (ind < px.size())
			{
				float z = px.getData()[ind];
				std::cout << "Kinect depth (x, y, z) = (" << x << ", " << y << ", " << z << ")" << std::endl;
			}
		}
	}
}


void KinectProjector::mouseReleased(int x, int y, int button)
{
	if (calibrationState == CALIBRATION_STATE_ROI_MANUAL_DETERMINATION && ROICalibState == ROI_CALIBRATION_STATE_INIT)
	{
		if (ROIStartPoint.x >= 0)
		{
			x = std::max(0, x);
			x = std::min((int)kinectRes.x - 1, x);
			y = std::max(0, y);
			y = std::min((int)kinectRes.y - 1, y);

			ROICurrentPoint.x = x;
			ROICurrentPoint.y = y;

			int xmin = std::min((int)ROIStartPoint.x, (int)ROICurrentPoint.x);
			int xmax = std::max((int)ROIStartPoint.x, (int)ROICurrentPoint.x);
			int ymin = std::min((int)ROIStartPoint.y, (int)ROICurrentPoint.y);
			int ymax = std::max((int)ROIStartPoint.y, (int)ROICurrentPoint.y);

			if ((xmax - xmin) < 10 || (ymax - ymin) < 10)
			{
				ofLogWarning("KinectProjector") << "Manual ROI too small (" << (xmax - xmin) << "x" << (ymax - ymin) << "), ignoring";
				ROIStartPoint.set(-1, -1);
				return;
			}

			ofRectangle tempRect(xmin, ymin, xmax - xmin, ymax - ymin);
			kinectROI = tempRect;
			setNewKinectROI();
			ROICalibState = ROI_CALIBRATION_STATE_DONE;
			calibrationText = "Manual ROI defined";
			updateStatusGUI();
		}
	}
}

void KinectProjector::mouseDragged(int x, int y, int button)
{
	if (calibrationState == CALIBRATION_STATE_ROI_MANUAL_DETERMINATION && ROICalibState == ROI_CALIBRATION_STATE_INIT)
	{
		x = std::max(0, x);
		x = std::min((int)kinectRes.x-1, x);
		y = std::max(0, y);
		y = std::min((int)kinectRes.y - 1, y);

		ROICurrentPoint.x = x;
		ROICurrentPoint.y = y;
	}
}

bool KinectProjector::getProjectionFlipped()
{
	return (kinectProjMatrix(0, 0) < 0);
}

void KinectProjector::setIsInverted(bool inv)
{
	isInverted = inv;
}

void KinectProjector::beginHUD()
{
	ofPushMatrix();
	if (isInverted)
	{
		ofTranslate(projRes.x, projRes.y);
		ofRotateDeg(180.0f);
	}
}

void KinectProjector::endHUD()
{
	ofPopMatrix();
}


void KinectProjector::updateCalibration()
{
    if (calibrationState == CALIBRATION_STATE_FULL_AUTO_CALIBRATION)
	{
        updateFullAutoCalibration();
    } else if (calibrationState == CALIBRATION_STATE_ROI_AUTO_DETERMINATION){
        updateROIAutoCalibration();
    }
	//else if (calibrationState == CALIBRATION_STATE_ROI_MANUAL_DETERMINATION)
	//{
 //       updateROIManualCalibration();
 //   } 
	else if (calibrationState == CALIBRATION_STATE_PROJ_KINECT_AUTO_CALIBRATION){
        updateProjKinectAutoCalibration();
    }else if (calibrationState == CALIBRATION_STATE_PROJ_KINECT_MANUAL_CALIBRATION) {
        updateProjKinectManualCalibration();
    }
}

void KinectProjector::updateFullAutoCalibration()
{
    if (fullCalibState == FULL_CALIBRATION_STATE_ROI_DETERMINATION)
	{
//        updateROIAutoCalibration();
		updateROIFromFile();
        if (applicationState == APPLICATION_STATE_CALIBRATING && ROICalibState == ROI_CALIBRATION_STATE_DONE) 
		{
            fullCalibState = FULL_CALIBRATION_STATE_AUTOCALIB;
            autoCalibState = AUTOCALIB_STATE_INIT_FIRST_PLANE;
        }
    } 
	else if (fullCalibState == FULL_CALIBRATION_STATE_AUTOCALIB)
	{
        updateProjKinectAutoCalibration();
        if (autoCalibState == AUTOCALIB_STATE_DONE)
		{
            fullCalibState = FULL_CALIBRATION_STATE_DONE;
        }
    }
}

void KinectProjector::updateROIAutoCalibration()
{
    //updateROIFromColorImage();
    updateROIFromDepthImage();
}

void KinectProjector::updateROIFromCalibration()
{
	if (!kinectOpened)
	{
		calibrationText = "Kinect not connected";
		updateStatusGUI();
		showAlertModal("Auto Adjust ROI", "Kinect sensor is not running. Please check USB and power connections.");
		return;
	}
	if (!projKinectCalibrated)
	{
		calibrationText = "Calibrate projector first";
		updateStatusGUI();
		showAlertModal("Auto Adjust ROI", "Projector and Kinect are not calibrated yet. Please calibrate first.");
		return;
	}
	if (!basePlaneComputed)
	{
		ofLogWarning("KinectProjector") << "updateROIFromCalibration(): basePlane not computed yet, using current basePlaneOffset.z=" << basePlaneOffset.z;
	}
	ofVec2f a = worldCoordTokinectCoord(projCoordAndWorldZToWorldCoord(0, 0, basePlaneOffset.z));
	ofVec2f b = worldCoordTokinectCoord(projCoordAndWorldZToWorldCoord(projRes.x, 0, basePlaneOffset.z));
	ofVec2f c = worldCoordTokinectCoord(projCoordAndWorldZToWorldCoord(projRes.x, projRes.y, basePlaneOffset.z));
	ofVec2f d = worldCoordTokinectCoord(projCoordAndWorldZToWorldCoord(0, projRes.y, basePlaneOffset.z));
	std::array<float, 4> xs = {a.x, b.x, c.x, d.x};
	std::array<float, 4> ys = {a.y, b.y, c.y, d.y};
	std::sort(xs.begin(), xs.end());
	std::sort(ys.begin(), ys.end());
	float newLeft = std::max(xs[1], kinectROI.getLeft());
	float newRight = std::min(xs[2], kinectROI.getRight());
	float newTop = std::max(ys[1], kinectROI.getTop());
	float newBottom = std::min(ys[2], kinectROI.getBottom());
	if (newRight - newLeft < 10.0f || newBottom - newTop < 10.0f)
	{
		ofLogWarning("KinectProjector") << "updateROIFromCalibration(): computed overlap too small, keeping existing kinectROI";
		showAlertModal("Auto Adjust ROI", "Could not auto-adjust ROI cleanly inside the projected area. Keeping current sand region.");
		return;
	}
	kinectROI = ofRectangle(ofPoint(newLeft, newTop), ofPoint(newRight, newBottom));

	kinectROI.standardize();
	ofLogVerbose("KinectProjector") << "updateROIFromCalibration(): final kinectROI : " << kinectROI;
	setNewKinectROI();
}

//TODO: update color image ROI acquisition to use calibration modal
void KinectProjector::updateROIFromColorImage()
{
    fboProjWindow.begin();
    ofClear(255, 255, 255, 255);
    fboProjWindow.end();
    if (ROICalibState == ROI_CALIBRATION_STATE_INIT) { // set kinect to max depth range
        ROICalibState = ROI_CALIBRATION_STATE_MOVE_UP;
        large = ofPolyline();
        threshold = 90;
        
    } else if (ROICalibState == ROI_CALIBRATION_STATE_MOVE_UP) {
        while (threshold < 255){
            kinectColorImage.setROI(0, 0, kinectRes.x, kinectRes.y);
            thresholdedImage = kinectColorImage;
            cv::Mat threshMat = ofxCv::toCv(thresholdedImage);
            cv::threshold(threshMat, threshMat, threshold, 255, cv::THRESH_BINARY_INV);
            thresholdedImage.flagImageChanged();
            contourFinder.findContours(thresholdedImage, 12, kinectRes.x*kinectRes.y, 5, true);
            ofPolyline small = ofPolyline();
            for (int i = 0; i < contourFinder.nBlobs; i++) {
                ofxCvBlob blobContour = contourFinder.blobs[i];
                if (blobContour.hole) {
                    ofPolyline poly = ofPolyline(blobContour.pts);
                    if (poly.inside(kinectRes.x/2, kinectRes.y/2))
                    {
                        if (small.size() == 0 || poly.getArea() < small.getArea()) {
                            small = poly;
                        }
                    }
                }
            }
            ofLogVerbose("KinectProjector") << "KinectProjector.updateROIFromColorImage(): small.getArea(): " << small.getArea() ;
            ofLogVerbose("KinectProjector") << "KinectProjector.updateROIFromColorImage(): large.getArea(): " << large.getArea() ;
            if (large.getArea() < small.getArea())
            {
                ofLogVerbose("KinectProjector") << "updateROIFromColorImage(): We take the largest contour line surroundings the center of the screen at all threshold level" ;
                large = small;
            }
            threshold+=1;
        }
        kinectROI = large.getBoundingBox();
        kinectROI.standardize();
        ofLogVerbose("KinectProjector") << "updateROIFromColorImage(): kinectROI : " << kinectROI ;
        ROICalibState = ROI_CALIBRATION_STATE_DONE;
        setNewKinectROI();
    } else if (ROICalibState == ROI_CALIBRATION_STATE_DONE){
    }
}

void KinectProjector::updateROIFromDepthImage(){
    if (ROICalibState == ROI_CALIBRATION_STATE_INIT) {
        if (calibModal) calibModal->setMessage("Enlarging acquisition area & resetting buffers.");
        setMaxKinectGrabberROI();
        if (calibModal) calibModal->setMessage("Stabilizing acquisition.");
        ROICalibState = ROI_CALIBRATION_STATE_READY_TO_MOVE_UP;
    } else if (ROICalibState == ROI_CALIBRATION_STATE_READY_TO_MOVE_UP && imageStabilized) {
        if (calibModal) calibModal->setMessage("Scanning depth field to find sandbox walls.");
        ofLogVerbose("KinectProjector") << "updateROIFromDepthImage(): ROI_CALIBRATION_STATE_READY_TO_MOVE_UP: got a stable depth image" ;
        ROICalibState = ROI_CALIBRATION_STATE_MOVE_UP;
        large = ofPolyline();
        ofxCvFloatImage temp;
        temp.setUseTexture(false);
        temp.setFromPixels(FilteredDepthImage.getFloatPixelsRef().getData(), kinectRes.x, kinectRes.y);
        temp.setNativeScale(FilteredDepthImage.getNativeScaleMin(), FilteredDepthImage.getNativeScaleMax());
        temp.convertToRange(0, 1);
        thresholdedImage.setFromPixels(temp.getFloatPixelsRef());
        threshold = 0; // We go from the higher distance to the kinect (lower position) to the lower distance
    } else if (ROICalibState == ROI_CALIBRATION_STATE_MOVE_UP) {
        int stepsThisTick = 0;
        const int maxStepsPerTick = 16;
        while (threshold < 255 && stepsThisTick < maxStepsPerTick) {
            cv::Mat threshMat = ofxCv::toCv(thresholdedImage);
            cv::threshold(threshMat, threshMat, 255 - threshold, 255, cv::THRESH_TOZERO_INV);
            thresholdedImage.flagImageChanged();
            contourFinder.findContours(thresholdedImage, 12, kinectRes.x*kinectRes.y, 5, true, false);
            ofPolyline small = ofPolyline();
            for (int i = 0; i < contourFinder.nBlobs; i++) {
                ofxCvBlob blobContour = contourFinder.blobs[i];
                if (blobContour.hole) {
                    ofPolyline poly = ofPolyline(blobContour.pts);
                    if (poly.inside(kinectRes.x/2, kinectRes.y/2))
                    {
                        if (small.size() == 0 || poly.getArea() < small.getArea()) {
                            small = poly;
                        }
                    }
                }
            }
            if (large.getArea() < small.getArea())
            {
                ofLogVerbose("KinectProjector") << "updateROIFromDepthImage(): updating ROI" ;
                large = small;
            }
            threshold += 1;
            stepsThisTick++;
        }
        if (threshold < 255) {
            return;
        }
        if (large.getArea() == 0)
        {
            ofLogVerbose("KinectProjector") << "Calibration failed: The sandbox walls could not be found";
            applicationState = APPLICATION_STATE_SETUP;
            fullCalibState = FULL_CALIBRATION_STATE_DONE;
            if (calibModal) calibModal->hide();
            TemporalFrameFilter.ClearData();
            updateKinectGrabberROI(kinectROI);
            restoreGrabberMaxOffset();
            calibrationText = "Failed to detect sandbox walls";
            updateStatusGUI();
            showAlertModal("Calibration failed", "The sandbox walls could not be found.");
        } else {
            kinectROI = large.getBoundingBox();
            kinectROI.standardize();
            if (calibModal) calibModal->setMessage("Sand area successfully detected");
            ofLogVerbose("KinectProjector") << "updateROIFromDepthImage(): final kinectROI : " << kinectROI ;
            setNewKinectROI();
            if (calibrationState == CALIBRATION_STATE_ROI_AUTO_DETERMINATION)
            {
                applicationState = APPLICATION_STATE_SETUP;
                if (calibModal) calibModal->hide();
                TemporalFrameFilter.ClearData();
                updateStatusGUI();
            }
        }
        ROICalibState = ROI_CALIBRATION_STATE_DONE;
    } else if (ROICalibState == ROI_CALIBRATION_STATE_DONE){
    }
}

void KinectProjector::updateROIFromFile()
{
	string settingsFile = "settings/kinectProjectorSettings.xml";

	ofXml xml;
	if (xml.load(settingsFile))
	{
		auto root = xml.getChild("KINECTSETTINGS");
		if (root && root.getChild("kinectROI"))
		{
			ofRectangle parsedROI;
			if (parseRectangle(root.getChild("kinectROI").getValue(), parsedROI))
			{
				kinectROI = parsedROI;
				setNewKinectROI();
				ROICalibState = ROI_CALIBRATION_STATE_DONE;
				return;
			}
			ofLogWarning("KinectProjector") << "updateROIFromFile(): invalid kinectROI value in " << settingsFile;
		}
	}
	ofLogWarning("KinectProjector") << "updateROIFromFile(): could not read valid ROI from " << settingsFile;
	abortCalibration("Failed to load Kinect ROI");
	showAlertModal("Calibration failed", "Could not load a valid Kinect ROI from settings. Please draw or adjust the ROI first.");
}

void KinectProjector::setMaxKinectGrabberROI(){
    updateKinectGrabberROI(ofRectangle(0, 0, kinectRes.x, kinectRes.y));
}

void KinectProjector::setNewKinectROI()
{
	CheckAndNormalizeKinectROI();

    // Cast to integer values and ensure zero z-offset
    kinectROI = ofRectangle(
        static_cast<int>(kinectROI.x),
        static_cast<int>(kinectROI.y),
        static_cast<int>(kinectROI.width),
        static_cast<int>(kinectROI.height));
    
	ofLogVerbose("KinectProjector") << "setNewKinectROI : " << kinectROI;

    // Update states variables
    ROIcalibrated = true;
//    ROIUpdated = true;
    saveCalibrationAndSettings();
    updateKinectGrabberROI(kinectROI);
	updateStatusGUI();
}

void KinectProjector::updateKinectGrabberROI(ofRectangle ROI){
    kinectgrabber.performInThread([ROI](KinectGrabber & kg) {
        kg.setKinectROI(ROI);
    });
//    while (kinectgrabber.isImageStabilized()){
//    } // Wait for kinectgrabber to reset buffers
    imageStabilized = false; // Now we can wait for a clean new depth frame
}

std::string KinectProjector::GetTimeAndDateString()
{
	const time_t t = time(0);
	const std::tm now = localTimeSafe(t);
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



bool KinectProjector::savePointPair()
{
	std::string ppK = ofToDataPath(DebugFileOutDir + "CalibrationPointPairsKinect.txt", true);
	std::string ppP = ofToDataPath(DebugFileOutDir + "CalibrationPointPairsProjector.txt", true);
	ensureParentDirectory(ppK, false);
	std::ofstream ppKo(ppK);
	std::ofstream ppPo(ppP);
	if (!ppKo.is_open() || !ppPo.is_open())
		return false;

	for (size_t i = 0; i < pairsKinect.size(); i++)
	{
		ppKo << pairsKinect[i].x << " " << pairsKinect[i].y << " " << pairsKinect[i].z << " " << i << std::endl;
	}

	for (size_t i = 0; i < pairsProjector.size(); i++)
	{
		ppPo << pairsProjector[i].x << " " << pairsProjector[i].y << " " << i << std::endl;
	}
	return ppKo.good() && ppPo.good();
}


void KinectProjector::updateProjKinectAutoCalibration()
{
    if (autoCalibState == AUTOCALIB_STATE_INIT_FIRST_PLANE)
	{
        kinectgrabber.performInThread([](KinectGrabber & kg) {
            kg.setMaxOffset(0);
            kg.resetBuffers();
        });
		imageStabilized = false;
		calibrationText = "Stabilizing acquisition";
        autoCalibState = AUTOCALIB_STATE_INIT_POINT;
		updateStatusGUI();
    } 
	else if (autoCalibState == AUTOCALIB_STATE_INIT_POINT && imageStabilized)
	{
		calibrationText = "Acquiring sea level plane";
		updateStatusGUI();
		if (!updateBasePlane()) // Find base plane
		{
			abortCalibration("Failed to acquire sea level plane");
			showAlertModal("Calibration failed", "Could not acquire the sand base plane. Please flatten the sand inside the selected ROI and try again.");
			return;
		}
		calibrationText = "Sea level plane estimated";
		updateStatusGUI();

        // Scale chessboard (rounded to a multiple of lcm(chessboardX=5, chessboardY=4) = 20
        // so tile edges align without subpixel/integer-division seams) and corner spread
        // proportionally to projector resolution.
        const int rawBoardSize = std::max(80, std::min(300, static_cast<int>(std::min(projRes.x * 0.30f, projRes.y * 0.35f))));
        chessboardSize = std::max(80, (rawBoardSize / 20) * 20);
        const float halfBoard = static_cast<float>(chessboardSize) * 0.5f;
        const float marginX = std::max(halfBoard + 10.0f, projRes.x * 0.18f);
        const float marginY = std::max(halfBoard + 10.0f, projRes.y * 0.18f);
        const float farMarginX = std::max(halfBoard + 10.0f, projRes.x * 0.24f);
        const float farMarginY = std::max(halfBoard + 10.0f, projRes.y * 0.24f);
        const ofPoint sc(projRes.x * 0.5f, projRes.y * 0.5f);
        const float dxLow = std::max(10.0f, sc.x - marginX);
        const float dyLow = std::max(10.0f, sc.y - marginY);
        const float dxHigh = std::max(10.0f, sc.x - farMarginX);
        const float dyHigh = std::max(10.0f, sc.y - farMarginY);

        autoCalibPts.assign(10, ofPoint());
        autoCalibPts[0] = ofPoint(0, 0);               // Low center
        autoCalibPts[1] = ofPoint( dxLow, -dyLow);     // Low upper right
        autoCalibPts[2] = ofPoint( dxLow,  dyLow);     // Low lower right
        autoCalibPts[3] = ofPoint(-dxLow,  dyLow);     // Low lower left
        autoCalibPts[4] = ofPoint(-dxLow, -dyLow);     // Low upper left
        autoCalibPts[5] = ofPoint(0, 0);               // High center
        autoCalibPts[6] = ofPoint( dxHigh, -dyHigh);   // High upper right
        autoCalibPts[7] = ofPoint( dxHigh,  dyHigh);   // High lower right
        autoCalibPts[8] = ofPoint(-dxHigh,  dyHigh);   // High lower left
        autoCalibPts[9] = ofPoint(-dxHigh, -dyHigh);   // High upper left

		currentCalibPts = 0;
        upframe = false;
        trials = 0;
        totalPointTrials = 0;
		TemporalFrameCounter = 0;
		TemporalFrameFilter.ClearData();

		ofPoint dispPt = ofPoint(projRes.x / 2, projRes.y / 2) + autoCalibPts[currentCalibPts]; //
		drawChessboard(dispPt.x, dispPt.y, chessboardSize); // We can now draw the next chess board

        autoCalibState = AUTOCALIB_STATE_NEXT_POINT;
    } 
	else if (autoCalibState == AUTOCALIB_STATE_NEXT_POINT && imageStabilized)
	{
		// TemporalFrameFilter is cleared before each board position, so isValid() already means
		// bufferSize fresh frames have been accumulated for the current chessboard; wait just
		// a short settle margin (3 frames) instead of counting bufferSize a second time.
		if (TemporalFrameFilter.isValid()) {
			TemporalFrameCounter++;
		} else if (TemporalFrameCounter == 0) {
			ofLogVerbose("KinectProjector") << "autoCalib(): Waiting for temporal filter buffer (" << TemporalFrameFilter.getBufferSize() << " frames)";
			TemporalFrameCounter = -1; // Log fill-wait once per point/retry
		}

		if (TemporalFrameFilter.isValid() && TemporalFrameFilter.getBufferSize() > 0 && TemporalFrameCounter >= 3)
		{
			CalibrateNextPoint();
			TemporalFrameCounter = 0;
		}
	}
	else if (autoCalibState == AUTOCALIB_STATE_COMPUTE) 
	{
        applicationState = APPLICATION_STATE_SETUP;
        if (calibModal) calibModal->hide();
        TemporalFrameFilter.ClearData();
        updateKinectGrabberROI(kinectROI); // Goes back to kinectROI and maxoffset
        kinectgrabber.performInThread([mo = this->maxOffset](KinectGrabber & kg) {
            kg.setMaxOffset(mo);
        });
        if (pairsKinect.size() < 6 || pairsKinect.size() != pairsProjector.size()) {
            ofLogVerbose("KinectProjector") << "autoCalib(): Error: Insufficient points acquired (" << pairsKinect.size() << ")";
			restoreCalibrationState();
			restoreGrabberMaxOffset();
			TemporalFrameFilter.ClearData();
			calibrationText = "Calibration failed: Insufficient points acquired";
			autoCalibState = AUTOCALIB_STATE_DONE;
			updateStatusGUI();
			showAlertModal("Calibration failed", "Not enough chessboard points were acquired (need at least 6). Check lighting, projector brightness, and sand ROI.");
        } 
		else 
		{
            ofLogVerbose("KinectProjector") << "autoCalib(): Calibrating" ;
            auto evalMatrixError = [this](const ofMatrix4x4& mat, const vector<ofVec3f>& kPts, const vector<ofVec2f>& pPts) -> double {
                if (kPts.empty() || kPts.size() != pPts.size()) return std::numeric_limits<double>::infinity();
                double totalErr = 0.0;
                for (size_t i = 0; i < kPts.size(); i++) {
                    ofVec4f wc = kPts[i];
                    wc.w = 1.0f;
                    ofVec4f screenPos = mat * wc;
                    if (!std::isfinite(screenPos.x) || !std::isfinite(screenPos.y) || !std::isfinite(screenPos.z) || std::abs(screenPos.z) < 1e-6f) {
                        return std::numeric_limits<double>::infinity();
                    }
                    const double dx = static_cast<double>(screenPos.x / screenPos.z) - static_cast<double>(pPts[i].x);
                    const double dy = static_cast<double>(screenPos.y / screenPos.z) - static_cast<double>(pPts[i].y);
                    const double d = std::sqrt(dx * dx + dy * dy);
                    if (!std::isfinite(d)) return std::numeric_limits<double>::infinity();
                    totalErr += d;
                }
                return totalErr / static_cast<double>(kPts.size());
            };

            auto candidate = std::make_unique<ofxKinectProjectorToolkit>(projRes, kinectRes);
            bool solveOk = candidate->calibrate(pairsKinect, pairsProjector);
            double bestError = solveOk ? evalMatrixError(candidate->getProjectionMatrix(), pairsKinect, pairsProjector) : std::numeric_limits<double>::infinity();

            // Support Kinect mounted 180 degrees rotated relative to the projector:
            // cv::findChessboardCorners always orders corners in Kinect image row-major order,
            // so when rotated 180 deg each chessboard's 12-corner block is reversed relative to projector order.
            const size_t boardCorners = static_cast<size_t>((chessboardX - 1) * (chessboardY - 1));
            if ((!solveOk || !std::isfinite(bestError) || bestError > 50.0) &&
                boardCorners > 0 && pairsKinect.size() >= boardCorners && (pairsKinect.size() % boardCorners) == 0)
            {
                vector<ofVec3f> pairsKinectFlipped = pairsKinect;
                for (size_t b = 0; b + boardCorners <= pairsKinectFlipped.size(); b += boardCorners) {
                    std::reverse(pairsKinectFlipped.begin() + b, pairsKinectFlipped.begin() + b + boardCorners);
                }
                auto flippedCandidate = std::make_unique<ofxKinectProjectorToolkit>(projRes, kinectRes);
                if (flippedCandidate->calibrate(pairsKinectFlipped, pairsProjector)) {
                    const double flippedErr = evalMatrixError(flippedCandidate->getProjectionMatrix(), pairsKinectFlipped, pairsProjector);
                    if (std::isfinite(flippedErr) && flippedErr < bestError) {
                        pairsKinect = std::move(pairsKinectFlipped);
                        candidate = std::move(flippedCandidate);
                        solveOk = true;
                        bestError = flippedErr;
                    }
                }
            }

            ofLogVerbose("KinectProjector") << "autoCalib(): ReprojectionError " + ofToString(bestError);

            if (!solveOk || !std::isfinite(bestError) || bestError > 50.0)
            {
                ofLogVerbose("KinectProjector") << "autoCalib(): Calibration solve failed or ReprojectionError too big (preserving previous calibration if any)";
                restoreCalibrationState();
                restoreGrabberMaxOffset();
                TemporalFrameFilter.ClearData();
                applicationState = APPLICATION_STATE_SETUP;
                autoCalibState = AUTOCALIB_STATE_DONE;
                calibrationText = "Calibration failed - invalid projection matrix";
                updateStatusGUI();
                showAlertModal("Calibration failed", "Calibration solve failed or reprojection error was too large. Ensure both low and elevated board planes were scanned and try again.");
                return;
            }

            kpt = std::move(candidate);
            kinectProjMatrix = kpt->getProjectionMatrix();
            if (DumpDebugFiles) {
                ComputeReprojectionError(true);
            }

            projKinectCalibrated = true; // Update states variables
            projKinectCalibrationUpdated = true;
            calibrationFromXml = false;
            hasCalibSnapshot = false;
			applicationState = APPLICATION_STATE_SETUP;
			calibrationText = "Calibration successful";

			if (kpt->saveCalibration("settings/calibration.xml"))
			{
				ofLogVerbose("KinectProjector") << "update(): initialisation: Calibration saved ";
			}
			else {
				ofLogVerbose("KinectProjector") << "update(): initialisation: Calibration could not be saved ";
			}
			if (ROIcalibrated)
			{
				saveSettings();
			}
			updateStatusGUI();
        }
        autoCalibState = AUTOCALIB_STATE_DONE;
    }
	else if (!imageStabilized)
	{
		ofLogVerbose("KinectProjector") << "updateProjKinectAutoCalibration(): image not stabilised";
	}
	else if (autoCalibState == AUTOCALIB_STATE_DONE)
	{
    }
}

// Compute the error when using the projection matrix to project calibration Kinect points into Project space
// and comparing with calibration projector points
double KinectProjector::ComputeReprojectionError(bool WriteFile)
{
	if (pairsKinect.empty() || pairsKinect.size() != pairsProjector.size())
	{
		return std::numeric_limits<double>::infinity();
	}

	std::string oErrors = ofToDataPath(DebugFileOutDir + "CalibrationReprojectionErrors_" + GetTimeAndDateString() + ".txt", true);

	double PError = 0;

	for (size_t i = 0; i < pairsKinect.size(); i++)
	{
		ofVec4f wc = pairsKinect[i];
		wc.w = 1;

		ofVec4f screenPos = kinectProjMatrix*wc;
		if (!std::isfinite(screenPos.x) || !std::isfinite(screenPos.y) || !std::isfinite(screenPos.z) || std::abs(screenPos.z) < 1e-6f)
		{
			return std::numeric_limits<double>::infinity();
		}
		ofVec2f projectedPoint(screenPos.x / screenPos.z, screenPos.y / screenPos.z);
		ofVec2f projP = pairsProjector[i];

		double D = sqrt((projectedPoint.x - projP.x) * (projectedPoint.x - projP.x) + (projectedPoint.y - projP.y) * (projectedPoint.y - projP.y));
		if (!std::isfinite(D))
		{
			return std::numeric_limits<double>::infinity();
		}

		PError += D;
	}
	PError /= static_cast<double>(pairsKinect.size());
	if (!std::isfinite(PError))
	{
		return std::numeric_limits<double>::infinity();
	}

	if (WriteFile)
	{
		ensureParentDirectory(oErrors, false);
		std::ofstream fost2(oErrors.c_str());

		for (size_t i = 0; i < pairsKinect.size(); i++)
		{
			ofVec4f wc = pairsKinect[i];
			wc.w = 1;

			ofVec4f screenPos = kinectProjMatrix*wc;
			if (std::abs(screenPos.z) < 1e-6f)
				continue;
			ofVec2f projectedPoint(screenPos.x / screenPos.z, screenPos.y / screenPos.z);
			ofVec2f projP = pairsProjector[i];

			double D = sqrt((projectedPoint.x - projP.x) * (projectedPoint.x - projP.x) + (projectedPoint.y - projP.y) * (projectedPoint.y - projP.y));

			fost2 << wc.x << ", " << wc.y << ", " << wc.z << ", "
				<< projP.x << ", " << projP.y << ", " << projectedPoint.x << ", " << projectedPoint.y << ", " << D << std::endl;
		}
	}

	return PError;
}

void KinectProjector::CalibrateNextPoint()
{
	if (currentCalibPts < 5 || (upframe && currentCalibPts < 10))
	{
		if (!upframe)
		{
			calibrationText = "Calibration (low) # " + std::to_string(currentCalibPts + 1) + "/5";
			updateStatusGUI();
		}
		else
		{
			calibrationText = "Calibration (high) #  " + std::to_string(currentCalibPts - 4) + "/5";
			updateStatusGUI();
		}
		if (calibModal) {
			calibModal->setMessage(calibrationText);
		}

		// Current RGB frame - probably with rolling shutter problems
		cvRgbImage = ofxCv::toCv(kinectColorImage.getPixels());

		unsigned char* filteredPixels = nullptr;
		if (TemporalFilteringType == 0)
			filteredPixels = TemporalFrameFilter.getMedianFilteredImage();
		else if (TemporalFilteringType == 1)
			filteredPixels = TemporalFrameFilter.getAverageFilteredColImage();

		if (!filteredPixels || kinectColorImage.width <= 0 || kinectColorImage.height <= 0)
		{
			ofLogWarning("KinectProjector") << "CalibrateNextPoint(): temporal color buffer not ready";
			return;
		}

		ofxCvGrayscaleImage tempImage;
		tempImage.setUseTexture(false);
		tempImage.setFromPixels(filteredPixels, kinectColorImage.width, kinectColorImage.height);
		
		ProcessChessBoardInput(tempImage);

		if (DumpDebugFiles)
		{
			std::string tname = DebugFileOutDir + "ChessboardImage_" + GetTimeAndDateString() + "_" + ofToString(currentCalibPts) + "_try_" + ofToString(trials) + ".png";
			ensureParentDirectory(tname, true);
			ofSaveImage(tempImage.getPixels(), tname);
		}

		cvGrayImage = ofxCv::toCv(tempImage.getPixels());

		cv::Rect tempROI((int)kinectROI.x, (int)kinectROI.y,(int)kinectROI.width, (int)kinectROI.height);
		tempROI &= cv::Rect(0, 0, cvGrayImage.cols, cvGrayImage.rows);
		if (tempROI.width <= 0 || tempROI.height <= 0)
		{
			ofLogWarning("KinectProjector") << "CalibrateNextPoint(): invalid kinectROI for chessboard detection";
			abortCalibration("Invalid ROI for chessboard detection");
			showAlertModal("Calibration failed", "Sand region (ROI) is out of camera bounds.");
			return;
		}
		cv::Mat cvGrayROI = cvGrayImage(tempROI);

		cv::Size patternSize = cv::Size(chessboardX - 1, chessboardY - 1);
		int chessFlags = 0;

		bool foundChessboard = findChessboardCorners(cvGrayROI, patternSize, cvPoints, chessFlags);

		if (!foundChessboard)
		{
			int adaptiveFlags = cv::CALIB_CB_ADAPTIVE_THRESH + cv::CALIB_CB_FAST_CHECK;
			foundChessboard = findChessboardCorners(cvGrayROI, patternSize, cvPoints, adaptiveFlags);
		}

		if (foundChessboard)
		{
			for (size_t i = 0; i < cvPoints.size(); i++)
			{
				cvPoints[i].x += tempROI.x;
				cvPoints[i].y += tempROI.y;
			}

			cornerSubPix(cvGrayImage, cvPoints, cv::Size(2, 2), cv::Size(-1, -1),   // Rasmus: changed search size to 2 from 11 - since this caused false findings
				cv::TermCriteria(cv::TermCriteria::EPS | cv::TermCriteria::MAX_ITER, 30, 0.1));

			drawChessboardCorners(cvRgbImage, patternSize, cv::Mat(cvPoints), foundChessboard);
			kinectColorImage.flagImageChanged();

			if (DumpDebugFiles)
			{
				std::string tname = DebugFileOutDir + "FoundChessboard_" + GetTimeAndDateString() + "_" + ofToString(currentCalibPts) + "_try_" + ofToString(trials) + ".png";
				ensureParentDirectory(tname, true);
				ofSaveImage(kinectColorImage.getPixels(), tname);
			}

			kinectColorImage.updateTexture();
			fboMainWindow.begin();
			ofPushStyle();
			ofSetColor(255, 255, 255);
			kinectColorImage.draw(0, 0);
			ofPopStyle();
			fboMainWindow.end();
			mainFboHasContent = true;

			ofLogVerbose("KinectProjector") << "autoCalib(): Chessboard found for point :" << currentCalibPts;
			bool okchess = addPointPair();

			if (okchess)
			{
				trials = 0;
				totalPointTrials = 0;
				currentCalibPts++;
				if (upframe && currentCalibPts >= 10)
				{
					calibrationText = "Updating acquisition ceiling";
					updateMaxOffset();
					autoCalibState = AUTOCALIB_STATE_COMPUTE;
					updateStatusGUI();
					return;
				}
				if (!upframe && currentCalibPts >= 5)
				{
					TemporalFrameFilter.ClearData();
					if (displayGui && confirmModal) {
						waitingForHighPlaneConfirm = true;
						if (calibModal) calibModal->hide();
						confirmModal->setTitle("Calibrate projector");
						confirmModal->setMessage("Please cover the sandbox with a board and press ok.");
						confirmModal->show();
					} else {
						if (calibModal) calibModal->hide();
						upframe = true;
						imageStabilized = false;
						kinectgrabber.performInThread([](KinectGrabber & kg) { kg.resetBuffers(); });
						if (currentCalibPts < static_cast<int>(autoCalibPts.size())) {
							ofPoint dispPt = ofPoint(projRes.x / 2, projRes.y / 2) + autoCalibPts[currentCalibPts];
							drawChessboard(dispPt.x, dispPt.y, chessboardSize);
						}
					}
					return;
				}
				if (currentCalibPts < static_cast<int>(autoCalibPts.size()))
				{
					ofPoint dispPt = ofPoint(projRes.x / 2, projRes.y / 2) + autoCalibPts[currentCalibPts];
					drawChessboard(dispPt.x, dispPt.y, chessboardSize);
				}
			}
			else
			{
				trials++;
				totalPointTrials++;
				ofLogVerbose("KinectProjector") << "autoCalib(): Depth points of chessboard not all found on trial : " << trials;
				const bool isCenterPt = (autoCalibPts[currentCalibPts].lengthSquared() < 1.0f);
				const int maxTotalTrials = isCenterPt ? 4 : 12;
				if (totalPointTrials >= maxTotalTrials)
				{
					abortCalibration("Calibration failed - could not read chessboard depth");
					showAlertModal("Calibration failed", "Could not acquire valid depth for the projected chessboard. Check that the sand/board is inside the Kinect ROI and not shadowed.");
					return;
				}
				if (trials > 3)
				{
					ofLogVerbose("KinectProjector") << "autoCalib(): Moving chessboard closer to center";
					autoCalibPts[currentCalibPts] = 4 * autoCalibPts[currentCalibPts] / 5;
					ofPoint dispPt = ofPoint(projRes.x / 2, projRes.y / 2) + autoCalibPts[currentCalibPts];
					drawChessboard(dispPt.x, dispPt.y, chessboardSize);
					trials = 0;
				}
			}
		}
		else
		{
			trials++;
			totalPointTrials++;
			ofLogVerbose("KinectProjector") << "autoCalib(): Chessboard not found on trial : " << trials;
			const bool isCenterPt = (autoCalibPts[currentCalibPts].lengthSquared() < 1.0f);
			const int maxTotalTrials = isCenterPt ? 4 : 12;
			if (totalPointTrials >= maxTotalTrials)
			{
				abortCalibration("Calibration failed - chessboard not detected");
				showAlertModal("Calibration failed", "Could not detect the projected chessboard. Check projector focus/brightness, ambient lighting, and sand ROI.");
				return;
			}
			if (trials > 3) 
			{
				ofLogVerbose("KinectProjector") << "autoCalib(): Chessboard could not be found moving chessboard closer to center ";
				autoCalibPts[currentCalibPts] = 3 * autoCalibPts[currentCalibPts] / 4;

				ofPoint dispPt = ofPoint(projRes.x / 2, projRes.y / 2) + autoCalibPts[currentCalibPts];
				drawChessboard(dispPt.x, dispPt.y, chessboardSize);
				trials = 0;
			}
		}
		// Always clear TemporalFrameFilter after each detection attempt or point advance
		// so the next point/retry accumulates fresh frames for the newly projected chessboard.
		TemporalFrameFilter.ClearData();
	}
	else
	{
		if (upframe)
		{ // We are done
			calibrationText = "Updating acquisition ceiling";
			updateMaxOffset(); // Find max offset
			autoCalibState = AUTOCALIB_STATE_COMPUTE;
			updateStatusGUI();
		}
		else
		{ // We ask for higher points
			TemporalFrameFilter.ClearData();
			if (displayGui && confirmModal) {
				waitingForHighPlaneConfirm = true;
				if (calibModal) calibModal->hide();
				confirmModal->setTitle("Calibrate projector");
				confirmModal->setMessage("Please cover the sandbox with a board and press ok.");
				confirmModal->show();
			} else {
				if (calibModal) calibModal->hide();
				upframe = true;
				imageStabilized = false;
				kinectgrabber.performInThread([](KinectGrabber & kg) { kg.resetBuffers(); });
				if (currentCalibPts < static_cast<int>(autoCalibPts.size())) {
					ofPoint dispPt = ofPoint(projRes.x / 2, projRes.y / 2) + autoCalibPts[currentCalibPts];
					drawChessboard(dispPt.x, dispPt.y, chessboardSize);
				}
			}
		}
	}
}

//TODO: Add manual Prj Kinect calibration
void KinectProjector::updateProjKinectManualCalibration(){
    // Draw a Chessboard
    drawChessboard(ofGetMouseX(), ofGetMouseY(), chessboardSize);
    // Try to find the chess board on the kinect color image
    cvRgbImage = ofxCv::toCv(kinectColorImage.getPixels());
    cv::Size patternSize = cv::Size(chessboardX-1, chessboardY-1);
    int chessFlags = cv::CALIB_CB_ADAPTIVE_THRESH + cv::CALIB_CB_FAST_CHECK;
    bool foundChessboard = findChessboardCorners(cvRgbImage, patternSize, cvPoints, chessFlags);
    if(foundChessboard) {
        cv::Mat gray;
        cvtColor(cvRgbImage, gray, cv::COLOR_RGB2GRAY);
        cornerSubPix(gray, cvPoints, cv::Size(11, 11), cv::Size(-1, -1),
                     cv::TermCriteria(cv::TermCriteria::EPS | cv::TermCriteria::MAX_ITER, 30, 0.1));
        drawChessboardCorners(cvRgbImage, patternSize, cv::Mat(cvPoints), foundChessboard);
    }
}

bool KinectProjector::updateBasePlane()
{
    ofRectangle smallROI = kinectROI;
    smallROI.scaleFromCenter(0.75); // Reduce ROI to avoid problems with borders
    ofLogVerbose("KinectProjector") << "updateBasePlane(): smallROI: " << smallROI ;
    int sw = static_cast<int>(smallROI.width);
    int sh = static_cast<int>(smallROI.height);
    int sl = static_cast<int>(smallROI.getLeft());
    int st = static_cast<int>(smallROI.getTop());
    ofLogVerbose("KinectProjector") << "updateBasePlane(): sw: " << sw << " sh : " << sh << " sl : " << sl << " st : " << st << " sw*sh : " << sw*sh ;
    if (sw <= 0 || sh <= 0) {
        ofLogVerbose("KinectProjector") << "updateBasePlane(): smallROI is null, cannot compute base plane normal" ;
        return false;
    }
    std::vector<ofVec3f> points;
    points.reserve(static_cast<size_t>(sw) * static_cast<size_t>(sh));
    for (int x = 0; x<sw; x++){
        for (int y = 0; y<sh; y ++){
            ofVec3f wp = kinectCoordToWorldCoord(x+sl, y+st);
            if (wp.z > 0.0f && wp.z < 3999.0f) {
                points.push_back(wp);
            }
        }
    }
    ofLogVerbose("KinectProjector") << "updateBasePlane(): Computing plane from " << points.size() << " valid points";
    if (points.size() < 3) {
        ofLogWarning("KinectProjector") << "updateBasePlane(): insufficient valid depth points";
        return false;
    }
    ofVec4f fittedEq = plane_from_points(points.data(), static_cast<int>(points.size()));
	if (fittedEq.x == 0 && fittedEq.y == 0 && fittedEq.z == 0)
	{
		ofLogVerbose("KinectProjector") << "updateBasePlane(): plane_from_points could not compute basePlane";
		return false;
	}
    basePlaneEq = fittedEq;

    basePlaneNormal = ofVec3f(basePlaneEq);
    float zIntercept = (std::abs(basePlaneEq.z) > 1e-6f) ? (-basePlaneEq.w / basePlaneEq.z) : -basePlaneEq.w;
    basePlaneOffset = ofVec3f(0, 0, zIntercept);
    basePlaneNormalBack = basePlaneNormal;
    basePlaneOffsetBack = basePlaneOffset;
    basePlaneUpdated = true;
	basePlaneComputed = true;
	updateStatusGUI();
	return true;
}

void KinectProjector::updateMaxOffset(){
    ofRectangle smallROI = kinectROI;
    smallROI.scaleFromCenter(0.75); // Reduce ROI to avoid problems with borders
    ofLogVerbose("KinectProjector") << "updateMaxOffset(): smallROI: " << smallROI ;
    int sw = static_cast<int>(smallROI.width);
    int sh = static_cast<int>(smallROI.height);
    int sl = static_cast<int>(smallROI.getLeft());
    int st = static_cast<int>(smallROI.getTop());
    ofLogVerbose("KinectProjector") << "updateMaxOffset(): sw: " << sw << " sh : " << sh << " sl : " << sl << " st : " << st << " sw*sh : " << sw*sh ;
    if (sw <= 0 || sh <= 0) {
        ofLogVerbose("KinectProjector") << "updateMaxOffset(): smallROI is null, cannot compute base plane normal" ;
        return;
    }
    std::vector<ofVec3f> points;
    points.reserve(static_cast<size_t>(sw) * static_cast<size_t>(sh));
    for (int x = 0; x<sw; x++){
        for (int y = 0; y<sh; y ++){
            ofVec3f wp = kinectCoordToWorldCoord(x+sl, y+st);
            if (wp.z > 0.0f && wp.z < 3999.0f) {
                points.push_back(wp);
            }
        }
    }
    ofLogVerbose("KinectProjector") << "updateMaxOffset(): Computing plane from " << points.size() << " valid points";
    if (points.size() < 3) {
        ofLogWarning("KinectProjector") << "updateMaxOffset(): insufficient valid depth points, keeping maxOffset=" << maxOffset;
        return;
    }
    ofVec4f eqoff = plane_from_points(points.data(), static_cast<int>(points.size()));
    if (eqoff.x == 0 && eqoff.y == 0 && eqoff.z == 0)
    {
        ofLogWarning("KinectProjector") << "updateMaxOffset(): plane_from_points could not compute ceiling plane, keeping maxOffset=" << maxOffset;
        return;
    }
    const float zIntercept = (std::abs(eqoff.z) > 1e-6f) ? (-eqoff.w / eqoff.z) : -eqoff.w;
    maxOffset = ofClamp(zIntercept - maxOffsetSafeRange, 0.0f, 3999.0f);
    maxOffsetBack = maxOffset;
    if (gui) {
        if (auto* ceilSlider = gui->getSlider("Ceiling")) {
            suppressGuiEvents = true;
            ceilSlider->setValue(0);
            suppressGuiEvents = false;
        }
    }
    // Update max Offset
    ofLogVerbose("KinectProjector") << "updateMaxOffset(): maxOffset" << maxOffset ;
    kinectgrabber.performInThread([mo = this->maxOffset](KinectGrabber & kg) {
        kg.setMaxOffset(mo);
    });
}

bool KinectProjector::addPointPair() {
    bool okchess = true;
    string resultMessage;
    ofLogVerbose("KinectProjector") << "addPointPair(): Adding point pair in kinect world coordinates" ;
    const size_t expectedCount = static_cast<size_t>((chessboardX - 1) * (chessboardY - 1));
    if (cvPoints.size() != expectedCount || currentProjectorPoints.size() != expectedCount) {
        ofLogWarning("KinectProjector") << "addPointPair(): mismatched chessboard point count";
        return false;
    }
    int nDepthPoints = 0;
    for (size_t i = 0; i < cvPoints.size(); i++) {
        ofVec3f worldPoint = kinectCoordToWorldCoord(cvPoints[i].x, cvPoints[i].y);
        if (worldPoint.z > 0.0f && worldPoint.z < 3999.0f) nDepthPoints++;
    }
    if (static_cast<size_t>(nDepthPoints) == expectedCount) {
        for (size_t i = 0; i < cvPoints.size(); i++) {
            ofVec3f worldPoint = kinectCoordToWorldCoord(cvPoints[i].x, cvPoints[i].y);
            pairsKinect.push_back(worldPoint);
            pairsProjector.push_back(currentProjectorPoints[i]);
        }
        resultMessage = "addPointPair(): Added " + ofToString(expectedCount) + " points pairs.";
		if (DumpDebugFiles)
		{
			savePointPair();
		}
    } else {
        resultMessage = "addPointPair(): Points not added because not all chessboard\npoints' depth known. Try re-positionining.";
        okchess = false;
    }
    ofLogVerbose("KinectProjector") << resultMessage ;
    return okchess;
}

void KinectProjector::askToFlattenSand(){
    fboProjWindow.begin();
    ofClear(255, 255, 255, 255);
    fboProjWindow.end();
    projFboHasContent = true;
    projSetupWhiteDrawn = true;
    if (displayGui && confirmModal) {
        waitingForFlattenSand = true;
        confirmModal->setMessage("Please flatten the sand surface.");
        confirmModal->show();
    } else {
        waitingForFlattenSand = false;
        updateStatusGUI();
    }
}

void KinectProjector::showAlertModal(const std::string& title, const std::string& message){
    if (displayGui && alertModal) {
        alertModal->setTitle(title);
        alertModal->alert(message);
    }
}

void KinectProjector::restoreGrabberMaxOffset(){
    kinectgrabber.performInThread([mo = this->maxOffset](KinectGrabber & kg) {
        kg.setMaxOffset(mo);
    });
}

void KinectProjector::snapshotCalibrationState() {
    hasCalibSnapshot = true;
    savedBasePlaneComputed = basePlaneComputed;
    savedBasePlaneNormalBack = basePlaneNormalBack;
    savedBasePlaneOffsetBack = basePlaneOffsetBack;
    savedBasePlaneEq = basePlaneEq;
    savedMaxOffsetBack = maxOffsetBack;
}

void KinectProjector::restoreCalibrationState() {
    if (!hasCalibSnapshot) {
        return;
    }
    basePlaneComputed = savedBasePlaneComputed;
    basePlaneNormalBack = savedBasePlaneNormalBack;
    basePlaneNormal = savedBasePlaneNormalBack;
    basePlaneOffsetBack = savedBasePlaneOffsetBack;
    basePlaneOffset = savedBasePlaneOffsetBack;
    basePlaneEq = savedBasePlaneEq;
    basePlaneUpdated = basePlaneComputed;
    maxOffsetBack = savedMaxOffsetBack;
    maxOffset = savedMaxOffsetBack;
    hasCalibSnapshot = false;
}

void KinectProjector::abortCalibration(const std::string& reason){
    waitingForFlattenSand = false;
    waitingForHighPlaneConfirm = false;
    if (confirmModal) confirmModal->hide();
    if (calibModal) calibModal->hide();
    TemporalFrameFilter.ClearData();
    pairsKinect.clear();
    pairsProjector.clear();
    autoCalibState = AUTOCALIB_STATE_DONE;
    ROICalibState = ROI_CALIBRATION_STATE_DONE;
    fullCalibState = FULL_CALIBRATION_STATE_DONE;
    applicationState = APPLICATION_STATE_SETUP;
    restoreCalibrationState();
    restoreGrabberMaxOffset();
    updateKinectGrabberROI(kinectROI);
    projSetupWhiteDrawn = false;
    calibrationText = reason;
    updateStatusGUI();
}

void KinectProjector::drawProjectorWindow(){
    if (projFboHasContent && fboProjWindow.isAllocated()) {
        ofPushStyle();
        ofSetColor(255, 255, 255);
        fboProjWindow.getTexture().draw(0, 0);
        ofPopStyle();
    }
}

void KinectProjector::drawMainWindow(float x, float y, float width, float height){

	if (mainFboHasContent && fboMainWindow.isAllocated()) {
		ofPushStyle();
		ofSetColor(255, 255, 255);
		fboMainWindow.draw(x, y, width, height);
		ofPopStyle();
	}

	if (displayGui)
	{
		if (gui)
			gui->draw();
		if (StatusGUI)
			StatusGUI->draw();
	}
}

void KinectProjector::drawChessboard(int x, int y, int chessboardSize) {
    fboProjWindow.begin();
    ofPushStyle();
    ofPushMatrix();
    ofFill();
    // Draw the calibration chess board on the projector window
    const float boardSizeF = static_cast<float>(chessboardSize);
    const float xf = x - boardSizeF * 0.5f; // x and y are chess board center coordinates
    const float yf = y - boardSizeF * 0.5f;

    currentProjectorPoints.clear();

    ofClear(255, 255, 255, 255);
    ofSetColor(0);
    ofTranslate(xf, yf);
    for (int j = 0; j < chessboardY; j++) {
        const float y0 = static_cast<float>(j) * boardSizeF / static_cast<float>(chessboardY);
        const float y1 = static_cast<float>(j + 1) * boardSizeF / static_cast<float>(chessboardY);
        for (int i = 0; i < chessboardX; i++) {
            const float x0 = static_cast<float>(i) * boardSizeF / static_cast<float>(chessboardX);
            const float x1 = static_cast<float>(i + 1) * boardSizeF / static_cast<float>(chessboardX);
            if (j > 0 && i > 0) {
                currentProjectorPoints.push_back(ofVec2f(xf + x0, yf + y0));
            }
            if ((i + j) % 2 == 0) ofDrawRectangle(x0, y0, x1 - x0, y1 - y0);
        }
    }
    ofPopMatrix();
    ofPopStyle();
    fboProjWindow.end();
    projFboHasContent = true;
}

void KinectProjector::drawGradField()
{
    ofPushStyle();
    ofClear(255, 0);
    for(int rowPos=0; rowPos< gradFieldrows ; rowPos++)
    {
        for(int colPos=0; colPos< gradFieldcols ; colPos++)
        {
            float x = colPos*gradFieldResolution + gradFieldResolution/2;
            float y = rowPos*gradFieldResolution  + gradFieldResolution/2;
            ofVec2f projectedPoint = kinectCoordToProjCoord(x, y);
            int ind = colPos + rowPos * gradFieldcols;
            if (ind < 0 || ind >= static_cast<int>(gradField.size()))
                continue;
            ofVec2f v2 = gradField[ind];
            v2 *= arrowLength;

            ofSetColor(255,0,0,255);
            if (ind == fishInd)
                ofSetColor(0,255,0,255);
            
            drawArrow(projectedPoint, v2);
        }
    }
    ofPopStyle();
}

void KinectProjector::drawArrow(ofVec2f projectedPoint, ofVec2f v1)
{
    float angle = ofRadToDeg(atan2(v1.y,v1.x));
    float length = v1.length();
    ofFill();
    ofPushMatrix();
    ofTranslate(projectedPoint);
    ofRotateDeg(angle);
    ofDrawLine(0, 0, length, 0);
    ofDrawLine(length, 0, length-7, 5);
    ofDrawLine(length, 0, length-7, -5);
    ofPopMatrix();
}

void KinectProjector::updateNativeScale(float scaleMin, float scaleMax){
    FilteredDepthImage.setNativeScale(scaleMin, scaleMax);
}

ofVec2f KinectProjector::kinectCoordToProjCoord(float x, float y) // x, y in kinect pixel coord
{
    return worldCoordToProjCoord(kinectCoordToWorldCoord(x, y));
}

ofVec2f KinectProjector::kinectCoordToProjCoord(float x, float y, float z)
{
	ofVec4f kc = ofVec2f(x, y);
	kc.z = z;
	kc.w = 1;
	ofVec4f wc = kinectWorldMatrix*kc*kc.z;

	return worldCoordToProjCoord(wc);
}

ofVec2f KinectProjector::worldCoordToProjCoord(ofVec3f vin)
{
    ofVec4f wc = vin;
    wc.w = 1;
    ofVec4f screenPos = kinectProjMatrix*wc;
    if (std::abs(screenPos.z) < 1e-6f)
        return ofVec2f(0.0f, 0.0f);
    ofVec2f projectedPoint(screenPos.x/screenPos.z, screenPos.y/screenPos.z);
    return projectedPoint;
}

ofVec3f KinectProjector::projCoordAndWorldZToWorldCoord(float projX, float projY, float worldZ)
{
	float a = kinectProjMatrix(0, 0) - kinectProjMatrix(2, 0)*projX;
	float b = kinectProjMatrix(0, 1) - kinectProjMatrix(2, 1)*projX;
	float c = (kinectProjMatrix(2, 2)*worldZ + 1)*projX - (kinectProjMatrix(0, 2)*worldZ + kinectProjMatrix(0, 3));
	float d = kinectProjMatrix(1, 0) - kinectProjMatrix(2, 0)*projY;
	float e = kinectProjMatrix(1, 1) - kinectProjMatrix(2, 1)*projY;
	float f = (kinectProjMatrix(2, 2)*worldZ + 1)*projY - (kinectProjMatrix(1, 2)*worldZ + kinectProjMatrix(1, 3));
	
	float det = a*e - b*d;
	if (std::abs(det) < 1e-6f)
		return ofVec3f(0);
	float y = (a*f - d*c) / det;
	float x = (c*e - b*f) / det;
	return ofVec3f(x, y, worldZ);
}

ofVec3f KinectProjector::kinectCoordToWorldCoord(float x, float y) // x, y in kinect pixel coord
{
	if (!std::isfinite(x) || !std::isfinite(y))
	{
		return ofVec3f(0.0f, 0.0f, 0.0f);
	}
	const auto& pix = FilteredDepthImage.getFloatPixelsRef();
	const float* data = pix.getData();
	if (!pix.isAllocated() || data == nullptr || kinectRes.x <= 0 || kinectRes.y <= 0)
	{
		return ofVec3f(0.0f, 0.0f, 0.0f);
	}
	if (y < 0)
		y = 0;
	if (y >= kinectRes.y)
		y = kinectRes.y - 1;
	if (x < 0)
		x = 0;
	if (x >= kinectRes.x)
		x = kinectRes.x - 1;

    ofVec4f kc = ofVec2f(x, y);
    int ind = static_cast<int>(y) * static_cast<int>(kinectRes.x) + static_cast<int>(x);
    if (ind < 0 || static_cast<size_t>(ind) >= pix.size())
    {
        return ofVec3f(0.0f, 0.0f, 0.0f);
    }
    kc.z = data[ind];

    kc.w = 1;
    ofVec4f wc = kinectWorldMatrix*kc*kc.z;
    return ofVec3f(wc);
}

ofVec2f KinectProjector::worldCoordTokinectCoord(ofVec3f wc)
{
	if (std::abs(wc.z) < 1e-6f ||
	    std::abs(kinectWorldMatrix(0, 0)) < 1e-6f ||
	    std::abs(kinectWorldMatrix(1, 1)) < 1e-6f)
	{
		return ofVec2f(0.0f, 0.0f);
	}
	float x = (wc.x / wc.z - kinectWorldMatrix(0, 3)) / kinectWorldMatrix(0, 0);
	float y = (wc.y / wc.z - kinectWorldMatrix(1, 3)) / kinectWorldMatrix(1, 1);
	return ofVec2f(x, y);
}

ofVec3f KinectProjector::RawKinectCoordToWorldCoord(float x, float y) // x, y in kinect pixel coord
{
    ofVec4f kc = ofVec3f(x, y, kinectgrabber.getRawDepthAt(static_cast<int>(x), static_cast<int>(y)));
    kc.w = 1;
    ofVec4f wc = kinectWorldMatrix*kc*kc.z;
    return ofVec3f(wc);
}

float KinectProjector::elevationAtKinectCoord(float x, float y) // x, y in kinect pixel coordinate
{
    ofVec4f wc = kinectCoordToWorldCoord(x, y);
    if (wc.z <= 0.0f || wc.z >= 3999.0f) {
        return -1000.0f;
    }
    wc.w = 1;
    float elevation = -basePlaneEq.dot(wc);
    return elevation;
}

float KinectProjector::elevationToKinectDepth(float elevation, float x, float y) // x, y in kinect pixel coordinate
{
    const float u = kinectWorldMatrix(0, 0) * x + kinectWorldMatrix(0, 3);
    const float v = kinectWorldMatrix(1, 1) * y + kinectWorldMatrix(1, 3);
    const float denom = basePlaneEq.x * u + basePlaneEq.y * v + basePlaneEq.z;
    if (std::abs(denom) < 1e-6f)
        return 0.0f;
    return -(basePlaneEq.w + elevation) / denom;
}

ofVec2f KinectProjector::gradientAtKinectCoord(float x, float y){
    if (gradField.empty() || gradFieldcols <= 0 || gradFieldrows <= 0 || gradFieldResolution <= 0)
        return ofVec2f(0);
    int col = ofClamp(static_cast<int>(floor(x / gradFieldResolution)), 0, static_cast<int>(gradFieldcols) - 1);
    int row = ofClamp(static_cast<int>(floor(y / gradFieldResolution)), 0, static_cast<int>(gradFieldrows) - 1);
    int ind = col + gradFieldcols * row;
    if (ind < 0 || static_cast<size_t>(ind) >= gradField.size())
        return ofVec2f(0);
    fishInd = ind;
    return gradField[ind];
}

void KinectProjector::setupGui(){
    // instantiate and position the gui //
    gui = new ofxDatGui( ofxDatGuiAnchor::TOP_RIGHT );
	gui->addButton("RUN!")->setName("Start Application");
	gui->addBreak();
    gui->addFRM();
	fpsKinectText = gui->addTextInput("Kinect FPS", "0.00");
    gui->addBreak();
    
    auto advancedFolder = gui->addFolder("Advanced", ofColor::purple);
    advancedFolder->addToggle("Inverted", isInverted);
    advancedFolder->addToggle("Display kinect depth view", drawKinectView)->setName("Draw kinect depth view");
	advancedFolder->addToggle("Display kinect color view", drawKinectColorView)->setName("Draw kinect color view");
	advancedFolder->addToggle("Dump Debug", DumpDebugFiles);
	advancedFolder->addSlider("Ceiling", -300, 300, 0);
    advancedFolder->addToggle("Spatial filtering", spatialFiltering);
	advancedFolder->addToggle("Inpaint outliers", doInpainting);
	advancedFolder->addToggle("Full Frame Filtering", doFullFrameFiltering);
	advancedFolder->addToggle("Quick reaction", followBigChanges);
    advancedFolder->addSlider("Averaging", 1, 40, numAveragingSlots)->setPrecision(0);
	advancedFolder->addSlider("Tilt X", -30, 30, 0);
	advancedFolder->addSlider("Tilt Y", -30, 30, 0);
	advancedFolder->addSlider("Vertical offset", -100, 100, 0);
	advancedFolder->addButton("Reset sea level");
	advancedFolder->addBreak();
	
	auto calibrationFolder = gui->addFolder("Calibration", ofColor::darkCyan);
	calibrationFolder->addButton("Manually define sand region");
	calibrationFolder->addButton("Automatically calibrate kinect & projector");
	calibrationFolder->addButton("Auto Adjust ROI");
	calibrationFolder->addToggle("Show ROI on sand", doShowROIonProjector);

	//	advancedFolder->addButton("Draw ROI")->setName("Draw ROI");
 //   advancedFolder->addButton("Calibrate")->setName("Full Calibration");
//	advancedFolder->addButton("Update ROI from calibration");
//    gui->addButton("Automatically detect sand region");
//    calibrationFolder->addButton("Manually define sand region");
//    gui->addButton("Automatically calibrate kinect & projector");
//    calibrationFolder->addButton("Manually calibrate kinect & projector");
    
//    gui->addBreak();
    gui->addHeader(":: Settings ::", false);
    
    // once the gui has been assembled, register callbacks to listen for component specific events //
    gui->onButtonEvent(this, &KinectProjector::onButtonEvent);
    gui->onToggleEvent(this, &KinectProjector::onToggleEvent);
    gui->onSliderEvent(this, &KinectProjector::onSliderEvent);

	// disactivate autodraw
	gui->setAutoDraw(false);

	StatusGUI = new ofxDatGui(ofxDatGuiAnchor::BOTTOM_LEFT);
	StatusGUI->addLabel("Application Status");
	StatusGUI->addLabel("Kinect Status");
	StatusGUI->addLabel("ROI Status");
	StatusGUI->addLabel("Baseplane Status");
	StatusGUI->addLabel("Calibration Status");
	StatusGUI->addLabel("Calibration Step");
	StatusGUI->addLabel("Projector Status");
	StatusGUI->addHeader(":: Status ::", false);
	StatusGUI->setAutoDraw(false);
}


void KinectProjector::startApplication()
{
	if (applicationState == APPLICATION_STATE_RUNNING)
	{
		applicationState = APPLICATION_STATE_SETUP;
		projSetupWhiteDrawn = false;
		updateStatusGUI();
		return;
	}
	if (applicationState == APPLICATION_STATE_CALIBRATING)
	{
		ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): we are calibrating ";
		return;
	}
	if (!kinectOpened)
	{
		ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): Kinect is not running ";
		if (displayGui)
		{
			showAlertModal("Start Application", "Kinect sensor is not running. Please check USB and power connections.");
		}
		return;
	}

	if (!projKinectCalibrated)
	{
		ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): Kinect projector not calibrated - trying to load calibration.xml";
		//Try to load calibration file if possible
		if (kpt->loadCalibration("settings/calibration.xml"))
		{
			ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): Calibration loaded ";
			kinectProjMatrix = kpt->getProjectionMatrix();
			ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): kinectProjMatrix: " << kinectProjMatrix;
			projKinectCalibrated = true;
			projKinectCalibrationUpdated = true;
			calibrationFromXml = true;
			updateStatusGUI();
		}
		else
		{
			ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): Calibration could not be loaded";
			calibrationText = "Calibration missing or incompatible";
			updateStatusGUI();
			if (displayGui)
			{
				showAlertModal("Start Application", "Calibration could not be loaded (missing settings/calibration.xml or projector/Kinect resolution mismatch). Please calibrate first.");
			}
			return;
		}
	}

	if (!ROIcalibrated)
	{
		ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): Kinect ROI not calibrated - trying to load kinectProjectorSettings.xml";
		//Try to load settings file if possible
		if (loadSettings())
		{
			ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): Settings loaded ";
			applyLoadedSettings();
			kinectgrabber.performInThread([roi = this->kinectROI, sf = this->spatialFiltering, fbc = this->followBigChanges, nas = this->numAveragingSlots, gfr = this->gradFieldResolution, mo = this->maxOffset, inp = this->doInpainting, ff = this->doFullFrameFiltering](KinectGrabber & kg) {
				kg.setInPainting(inp);
				kg.setupFramefilter(gfr, mo, roi, sf, fbc, nas);
				if (ff) {
					kg.setFullFrameFiltering(true, roi);
				}
			});
			imageStabilized = false;

			updateStatusGUI();
		}
		else 
		{
			ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): Settings could not be loaded ";
			calibrationText = "Settings missing or invalid";
			updateStatusGUI();
			if (displayGui)
			{
				showAlertModal("Start Application", "Could not load settings/kinectProjectorSettings.xml. Please define the sand region (ROI) and calibrate first.");
			}
			return;
		}
	}

	if (!basePlaneComputed)
	{
		ofLogVerbose("KinectProjector") << "KinectProjector.startApplication(): Baseplane not computed yet";
		calibrationText = "Baseplane not found - please calibrate";
		updateStatusGUI();
		if (displayGui)
		{
			showAlertModal("Start Application", "Base plane has not been measured yet. Please run 'Automatically calibrate kinect & projector' first.");
		}
		return;
	}

	// If all is well we are running
	TemporalFrameFilter.ClearData();
	applicationState = APPLICATION_STATE_RUNNING;
	fullCalibState = FULL_CALIBRATION_STATE_DONE;
	ROICalibState = ROI_CALIBRATION_STATE_DONE;
	autoCalibState = AUTOCALIB_STATE_DONE;
	drawKinectColorView = false;
	drawKinectView = false;
	if (gui)
	{
		suppressGuiEvents = true;
		if (auto* t = gui->getToggle("Draw kinect color view")) t->setChecked(drawKinectColorView);
		if (auto* t = gui->getToggle("Draw kinect depth view")) t->setChecked(drawKinectView);
		suppressGuiEvents = false;
	}
	updateStatusGUI();
}

void KinectProjector::startFullCalibration()
{
	if (!kinectOpened)
	{
		ofLogVerbose("KinectProjector") << "startFullCalibration(): Kinect not running";
		calibrationText = "Kinect not connected";
		updateStatusGUI();
		showAlertModal("Full calibration", "Kinect sensor is not running. Please check USB and power connections.");
		return;
	}
	if (applicationState == APPLICATION_STATE_CALIBRATING)
	{
		ofLogVerbose("KinectProjector") << "startFullCalibration(): we are already calibrating";
		return;
	}

	snapshotCalibrationState();
	pairsKinect.clear();
	pairsProjector.clear();
	waitingForHighPlaneConfirm = false;
	applicationState = APPLICATION_STATE_CALIBRATING;
    calibrationState = CALIBRATION_STATE_FULL_AUTO_CALIBRATION;
    fullCalibState = FULL_CALIBRATION_STATE_ROI_DETERMINATION;
	ROICalibState = ROI_CALIBRATION_STATE_INIT;
	if (confirmModal) confirmModal->setTitle("Full calibration");
    if (calibModal) calibModal->setTitle("Full calibration");
    askToFlattenSand();
    ofLogVerbose("KinectProjector") << "startFullCalibration(): Starting full calibration" ;
	updateStatusGUI();
}

void KinectProjector::startAutomaticROIDetection(){
	if (!kinectOpened)
	{
		ofLogVerbose("KinectProjector") << "startAutomaticROIDetection(): Kinect not running";
		calibrationText = "Kinect not connected";
		updateStatusGUI();
		showAlertModal("Detect sand region", "Kinect sensor is not running. Please check USB and power connections.");
		return;
	}
	if (applicationState == APPLICATION_STATE_CALIBRATING)
	{
		ofLogVerbose("KinectProjector") << "startAutomaticROIDetection(): we are already calibrating";
		return;
	}
	waitingForHighPlaneConfirm = false;
	applicationState = APPLICATION_STATE_CALIBRATING;
    calibrationState = CALIBRATION_STATE_ROI_AUTO_DETERMINATION;
    ROICalibState = ROI_CALIBRATION_STATE_INIT;
    ofLogVerbose("KinectProjector") << "onButtonEvent(): Finding ROI" ;
    if (confirmModal) confirmModal->setTitle("Detect sand region");
    if (calibModal) calibModal->setTitle("Detect sand region");
    askToFlattenSand();
    ofLogVerbose("KinectProjector") << "startAutomaticROIDetection(): starting ROI detection" ;
	updateStatusGUI();
}

void KinectProjector::startAutomaticKinectProjectorCalibration(){
	if (!kinectOpened)
	{
		ofLogVerbose("KinectProjector") << "startAutomaticKinectProjectorCalibration(): Kinect not running";
		calibrationText = "Kinect not connected";
		updateStatusGUI();
		showAlertModal("Calibrate projector", "Kinect sensor is not running. Please check USB and power connections.");
		return;
	}
	if (applicationState == APPLICATION_STATE_CALIBRATING)
	{
		abortCalibration("Terminated before completion");
		return;
	}
	if (!ROIcalibrated)
	{
		ofLogVerbose("KinectProjector") << "startAutomaticKinectProjectorCalibration(): ROI not defined";
		calibrationText = "Define sand region (ROI) first";
		updateStatusGUI();
		showAlertModal("Calibrate projector", "Sand region (ROI) is not defined yet. Click 'Manually define sand region' and drag a rectangle over the Kinect view first.");
		return;
	}

	calibrationText = "Starting projector/kinect calibration";

	snapshotCalibrationState();
	pairsKinect.clear();
	pairsProjector.clear();
	waitingForHighPlaneConfirm = false;
	applicationState = APPLICATION_STATE_CALIBRATING;
    calibrationState = CALIBRATION_STATE_PROJ_KINECT_AUTO_CALIBRATION;
    autoCalibState = AUTOCALIB_STATE_INIT_FIRST_PLANE;
    if (confirmModal) confirmModal->setTitle("Calibrate projector");
    if (calibModal) calibModal->setTitle("Calibrate projector");
    askToFlattenSand();
    ofLogVerbose("KinectProjector") << "startAutomaticKinectProjectorCalibration(): Starting autocalib" ;
	updateStatusGUI();
}

void KinectProjector::setSpatialFiltering(bool sspatialFiltering){
    spatialFiltering = sspatialFiltering;
    kinectgrabber.performInThread([sspatialFiltering](KinectGrabber & kg) {
        kg.setSpatialFiltering(sspatialFiltering);
    });
    if (ROIcalibrated) saveSettings();
	updateStatusGUI();
}

void KinectProjector::setInPainting(bool inp) {
	doInpainting = inp;
	kinectgrabber.performInThread([inp](KinectGrabber & kg) {
		kg.setInPainting(inp);
	});
	if (ROIcalibrated) saveSettings();
	updateStatusGUI();
}


void KinectProjector::setFullFrameFiltering(bool ff)
{
	doFullFrameFiltering = ff;
	ofRectangle ROI = kinectROI;
	kinectgrabber.performInThread([ff, ROI](KinectGrabber & kg) {
		kg.setFullFrameFiltering(ff, ROI);
	});
	if (ROIcalibrated) saveSettings();
	updateStatusGUI();
}

void KinectProjector::setFollowBigChanges(bool sfollowBigChanges){
    followBigChanges = sfollowBigChanges;
    kinectgrabber.performInThread([sfollowBigChanges](KinectGrabber & kg) {
        kg.setFollowBigChange(sfollowBigChanges);
    });
    if (ROIcalibrated) saveSettings();
	updateStatusGUI();
}

void KinectProjector::onButtonEvent(ofxDatGuiButtonEvent e){
    if (e.target->is("Full Calibration")) {
        startFullCalibration();
    } 
	else if (e.target->is("Start Application"))
	{
		startApplication();
	}
	else if (e.target->is("Update ROI from calibration")) {
		updateROIFromCalibration();
	} else if (e.target->is("Automatically detect sand region")) {
        startAutomaticROIDetection();
    } else if (e.target->is("Manually define sand region")){
		StartManualROIDefinition();
	}
	else if (e.target->is("Automatically calibrate kinect & projector")) {
        startAutomaticKinectProjectorCalibration();
    } else if (e.target->is("Manually calibrate kinect & projector")) {
        // Not implemented yet
    } else if (e.target->is("Reset sea level")){
		ResetSeaLevel();

    }
	else if (e.target->is("Auto Adjust ROI"))
	{
		updateROIFromCalibration();
	}
}

void KinectProjector::StartManualROIDefinition()
{
	if (applicationState == APPLICATION_STATE_CALIBRATING)
	{
		abortCalibration("Manually defining sand region");
	}
	else
	{
		waitingForFlattenSand = false;
		waitingForHighPlaneConfirm = false;
		applicationState = APPLICATION_STATE_SETUP;
	}
	if (!kinectOpened)
	{
		calibrationText = "Kinect not connected";
		updateStatusGUI();
		showAlertModal("Define sand region", "Kinect sensor is not running. Please check USB and power connections.");
		return;
	}
	if (!drawKinectView && !drawKinectColorView)
	{
		drawKinectColorView = true;
		if (gui)
		{
			suppressGuiEvents = true;
			if (auto* t = gui->getToggle("Draw kinect color view")) {
				t->setChecked(true);
			}
			suppressGuiEvents = false;
		}
	}
	calibrationState = CALIBRATION_STATE_ROI_MANUAL_DETERMINATION;
	ROICalibState = ROI_CALIBRATION_STATE_INIT;
	ROIStartPoint.x = -1;
	ROIStartPoint.y = -1;
	calibrationText = "Manually defining sand region";
	updateStatusGUI();
}

void KinectProjector::ResetSeaLevel()
{
	if (gui)
	{
		suppressGuiEvents = true;
		if (auto* s = gui->getSlider("Tilt X")) s->setValue(0);
		if (auto* s = gui->getSlider("Tilt Y")) s->setValue(0);
		if (auto* s = gui->getSlider("Vertical offset")) s->setValue(0);
		suppressGuiEvents = false;
	}
	basePlaneNormal = basePlaneNormalBack;
	basePlaneOffset = basePlaneOffsetBack;
	basePlaneEq = getPlaneEquation(basePlaneOffset, basePlaneNormal);
	basePlaneUpdated = true;
}

void KinectProjector::showROIonProjector(bool show)
{
	doShowROIonProjector = show;
	fboProjWindow.begin();
	ofClear(0, 0, 0, 0);
	fboProjWindow.end();
	projFboHasContent = false;
	projSetupWhiteDrawn = false;
}

bool KinectProjector::getDumpDebugFiles()
{
	return DumpDebugFiles;
}

void KinectProjector::onToggleEvent(ofxDatGuiToggleEvent e){
    if (suppressGuiEvents) {
        return;
    }
    if (e.target->is("Inverted")) {
        setIsInverted(e.checked);
        if (ROIcalibrated) {
            saveSettings();
        } else {
            const string settingsFile = "settings/kinectProjectorSettings.xml";
            ofXml xml;
            if (!xml.load(settingsFile) || !xml.getChild("KINECTSETTINGS")) {
                xml.clear();
                xml.appendChild("KINECTSETTINGS");
            }
            auto root = xml.getChild("KINECTSETTINGS");
            if (root) {
                auto invNode = root.getChild("Inverted");
                if (invNode) {
                    invNode.set(isInverted);
                } else {
                    root.appendChild("Inverted").set(isInverted);
                }
                ensureParentDirectory(settingsFile, true);
                saveXmlAtomic(xml, settingsFile, true);
            }
        }
    }
    else if (e.target->is("Spatial filtering")) {
		setSpatialFiltering(e.checked);
	}
	else if (e.target->is("Quick reaction")) {
		setFollowBigChanges(e.checked);
	}
	else if (e.target->is("Inpaint outliers")) {
		setInPainting(e.checked);
    } 
	else if (e.target->is("Full Frame Filtering")) {
		setFullFrameFiltering(e.checked);
	}
	else if (e.target->is("Draw kinect depth view")){
        drawKinectView = e.checked;
		if (drawKinectView)
		{
			drawKinectColorView = false;
			if (gui) {
				suppressGuiEvents = true;
				if (auto* t = gui->getToggle("Draw kinect color view")) t->setChecked(drawKinectColorView);
				suppressGuiEvents = false;
			}
		}
    }
	else if (e.target->is("Draw kinect color view")) {
		drawKinectColorView = e.checked;
		if (drawKinectColorView)
		{
			drawKinectView = false;
			if (gui) {
				suppressGuiEvents = true;
				if (auto* t = gui->getToggle("Draw kinect depth view")) t->setChecked(drawKinectView);
				suppressGuiEvents = false;
			}
		}
	}
	else if (e.target->is("Dump Debug"))
	{
		DumpDebugFiles = e.checked;
	}
	else if (e.target->is("Show ROI on sand"))
	{
		showROIonProjector(e.checked);
	}
}

void KinectProjector::onSliderEvent(ofxDatGuiSliderEvent e){
    if (suppressGuiEvents || !gui) {
        return;
    }
    if (e.target->is("Tilt X") || e.target->is("Tilt Y")) {
        auto* tx = gui->getSlider("Tilt X");
        auto* ty = gui->getSlider("Tilt Y");
        if (tx && ty) {
            basePlaneNormal = basePlaneNormalBack.getRotated(tx->getValue(), ofVec3f(1,0,0));
            basePlaneNormal.rotate(ty->getValue(), ofVec3f(0,1,0));
            basePlaneEq = getPlaneEquation(basePlaneOffset,basePlaneNormal);
            basePlaneUpdated = true;
        }
    } else if (e.target->is("Vertical offset")) {
        basePlaneOffset.z = basePlaneOffsetBack.z + e.value;
        basePlaneEq = getPlaneEquation(basePlaneOffset,basePlaneNormal);
        basePlaneUpdated = true;
    } else if (e.target->is("Ceiling")){
        maxOffset = ofClamp(maxOffsetBack - e.value, 0.0f, 3999.0f);
        ofLogVerbose("KinectProjector") << "onSliderEvent(): maxOffset" << maxOffset ;
        kinectgrabber.performInThread([mo = this->maxOffset](KinectGrabber & kg) {
            kg.setMaxOffset(mo);
        });
    } else if(e.target->is("Averaging")){
        const int slots = std::clamp(static_cast<int>(std::lround(e.value)), 1, 40);
        numAveragingSlots = slots;
        kinectgrabber.performInThread([slots](KinectGrabber & kg) {
            kg.setAveragingSlotsNumber(slots);
        });
    }
}

void KinectProjector::onConfirmModalEvent(ofxModalEvent e)
{
    if (e.type == ofxModalEvent::SHOWN)
	{
        ofLogVerbose("KinectProjector") << "Confirm modal window is open" ;
    }  
	else if (e.type == ofxModalEvent::HIDDEN)
	{
		if (applicationState == APPLICATION_STATE_CALIBRATING && (waitingForFlattenSand || waitingForHighPlaneConfirm))
		{
			abortCalibration("Terminated before completion");
		}
		ofLogVerbose("KinectProjector") << "Confirm modal window is closed" ;
    }   
	else if (e.type == ofxModalEvent::CANCEL)
	{
		abortCalibration("Terminated before completion");
        ofLogVerbose("KinectProjector") << "Modal cancel button pressed: Aborting" ;
    }
	else if (e.type == ofxModalEvent::CONFIRM)
	{
		if (applicationState == APPLICATION_STATE_CALIBRATING)
		{
            if (waitingForFlattenSand)
			{
                waitingForFlattenSand = false;
                if (displayGui && calibModal) {
                    calibModal->setMessage("Starting calibration...");
                    calibModal->show();
                }
            }  
			else if (waitingForHighPlaneConfirm &&
			         (calibrationState == CALIBRATION_STATE_PROJ_KINECT_AUTO_CALIBRATION || (calibrationState == CALIBRATION_STATE_FULL_AUTO_CALIBRATION && fullCalibState == FULL_CALIBRATION_STATE_AUTOCALIB)) &&
			         autoCalibState == AUTOCALIB_STATE_NEXT_POINT)
			{
                waitingForHighPlaneConfirm = false;
                if (!upframe)
				{
                    upframe = true;
                    trials = 0;
                    totalPointTrials = 0;
                    TemporalFrameCounter = 0;
                    TemporalFrameFilter.ClearData();
                    imageStabilized = false;
                    kinectgrabber.performInThread([](KinectGrabber & kg) {
                        kg.resetBuffers();
                    });
                    if (currentCalibPts < static_cast<int>(autoCalibPts.size()))
                    {
                        ofPoint dispPt = ofPoint(projRes.x / 2, projRes.y / 2) + autoCalibPts[currentCalibPts];
                        drawChessboard(dispPt.x, dispPt.y, chessboardSize);
                    }
                    if (displayGui && calibModal) {
                        calibModal->setMessage("Stabilizing high plane...");
                        calibModal->show();
                    }
                }
            }
        }
        ofLogVerbose("KinectProjector") << "Modal confirm button pressed" ;
    }
}

void KinectProjector::onCalibModalEvent(ofxModalEvent e)
{
    if (e.type == ofxModalEvent::SHOWN)
	{
		ofLogVerbose("KinectProjector") << "calib modal window is open";
    }  
	else if (e.type == ofxModalEvent::HIDDEN || e.type == ofxModalEvent::CANCEL || e.type == ofxModalEvent::CONFIRM)
	{
		if (applicationState == APPLICATION_STATE_CALIBRATING && !waitingForHighPlaneConfirm && !waitingForFlattenSand)
		{
			abortCalibration("Terminated before completion");
			ofLogVerbose("KinectProjector") << "Calibration modal closed/cancelled: Aborting";
		}
	}
}

void KinectProjector::saveCalibrationAndSettings()
{
	if (projKinectCalibrated)
	{
		if (kpt->saveCalibration("settings/calibration.xml"))
		{
			ofLogVerbose("KinectProjector") << "update(): initialisation: Calibration saved ";
		}
		else {
			ofLogVerbose("KinectProjector") << "update(): initialisation: Calibration could not be saved ";
		}
	}
	if (ROIcalibrated)
	{
		if (saveSettings())
		{
			ofLogVerbose("KinectProjector") << "update(): initialisation: Settings saved ";
		}
		else {
			ofLogVerbose("KinectProjector") << "update(): initialisation: Settings could not be saved ";
		}
	}
}

void KinectProjector::applyLoadedSettings()
{
    CheckAndNormalizeKinectROI();
    kinectROI = ofRectangle(
        static_cast<int>(kinectROI.x),
        static_cast<int>(kinectROI.y),
        static_cast<int>(kinectROI.width),
        static_cast<int>(kinectROI.height));
    ROIcalibrated = true;
    basePlaneComputed = loadedBasePlaneComputed;
    basePlaneUpdated = true;
}

bool KinectProjector::loadSettings(){
    string settingsFile = "settings/kinectProjectorSettings.xml";
    
    ofXml xml;
    if (!xml.load(settingsFile)) {
        ofLogWarning("KinectProjector") << "loadSettings(): Could not load " << ofToDataPath(settingsFile, true);
        return false;
    }
    auto root = xml.getChild("KINECTSETTINGS");
    if (!root) {
        ofLogWarning("KinectProjector") << "loadSettings(): Missing KINECTSETTINGS root element in " << settingsFile;
        return false;
    }
    auto invEarlyNode = root.getChild("Inverted");
    if (invEarlyNode) {
        isInverted = invEarlyNode.getBoolValue();
    }
    auto roiNode = root.getChild("kinectROI");
    auto normalNode = root.getChild("basePlaneNormalBack");
    auto offsetNode = root.getChild("basePlaneOffsetBack");
    auto eqNode = root.getChild("basePlaneEq");
    auto maxOffNode = root.getChild("maxOffsetBack");
    auto spatialNode = root.getChild("spatialFiltering");
    auto followNode = root.getChild("followBigChanges");
    auto avgNode = root.getChild("numAveragingSlots");
    if (!roiNode || !normalNode || !offsetNode || !eqNode ||
        !maxOffNode || !spatialNode || !followNode || !avgNode) {
        if (!roiNode && invEarlyNode) {
            ofLogNotice("KinectProjector") << "loadSettings(): Orientation-only settings loaded (no ROI/basePlane yet) in " << settingsFile;
        } else {
            ofLogError("KinectProjector") << "loadSettings(): Missing required XML element in " << settingsFile;
        }
        return false;
    }
    ofRectangle parsedROI;
    ofVec3f parsedNormal;
    ofVec3f parsedOffset;
    ofVec4f parsedEq;
    std::vector<float> maxOffVals;
    std::vector<float> avgVals;
    if (!parseRectangle(roiNode.getValue(), parsedROI)) {
        ofLogError("KinectProjector") << "loadSettings(): Invalid kinectROI value '" << roiNode.getValue() << "' in " << settingsFile;
        return false;
    }
    if (!parseVec3(normalNode.getValue(), parsedNormal) || parsedNormal.length() < EPSILON) {
        ofLogError("KinectProjector") << "loadSettings(): Invalid basePlaneNormalBack value '" << normalNode.getValue() << "' in " << settingsFile;
        return false;
    }
    if (!parseVec3(offsetNode.getValue(), parsedOffset)) {
        ofLogError("KinectProjector") << "loadSettings(): Invalid basePlaneOffsetBack value '" << offsetNode.getValue() << "' in " << settingsFile;
        return false;
    }
    if (!parseVec4(eqNode.getValue(), parsedEq)) {
        ofLogError("KinectProjector") << "loadSettings(): Invalid basePlaneEq value '" << eqNode.getValue() << "' in " << settingsFile;
        return false;
    }
    if (!parseFloatList(maxOffNode.getValue(), maxOffVals) || maxOffVals.size() != 1) {
        ofLogError("KinectProjector") << "loadSettings(): Invalid maxOffsetBack value '" << maxOffNode.getValue() << "' in " << settingsFile;
        return false;
    }
    if (!parseFloatList(avgNode.getValue(), avgVals) || avgVals.size() != 1) {
        ofLogError("KinectProjector") << "loadSettings(): Invalid numAveragingSlots value '" << avgNode.getValue() << "' in " << settingsFile;
        return false;
    }
    const float parsedMaxOffset = maxOffVals[0];

    parsedNormal.normalize();
    const float eqNormLen = ofVec3f(parsedEq.x, parsedEq.y, parsedEq.z).length();
    if (eqNormLen < EPSILON) {
        parsedEq = getPlaneEquation(parsedOffset, parsedNormal);
    } else if (std::abs(eqNormLen - 1.0f) > EPSILON) {
        parsedEq /= eqNormLen;
    }

    kinectROI = parsedROI;
    basePlaneNormalBack = parsedNormal;
    basePlaneNormal = basePlaneNormalBack;
    basePlaneOffsetBack = parsedOffset;
    basePlaneOffset = basePlaneOffsetBack;
    basePlaneEq = parsedEq;
    maxOffsetBack = ofClamp(parsedMaxOffset, 0.0f, 3999.0f);
    maxOffset = maxOffsetBack;
    spatialFiltering = spatialNode.getBoolValue();
    followBigChanges = followNode.getBoolValue();
    numAveragingSlots = std::clamp(static_cast<int>(std::lround(avgVals[0])), 1, 40);
	auto bpNode = root.getChild("basePlaneComputed");
	if (bpNode) {
		loadedBasePlaneComputed = bpNode.getBoolValue();
	} else {
		// Backward compatibility: older XMLs omit <basePlaneComputed>; treat as computed
		// unless it still matches the uncalibrated hardcoded default (0,0,1) / (0,0,870).
		loadedBasePlaneComputed = (basePlaneOffsetBack.distance(ofVec3f(0.0f, 0.0f, 870.0f)) > 1e-2f ||
		                           basePlaneNormalBack.distance(ofVec3f(0.0f, 0.0f, 1.0f)) > 1e-3f);
	}
	auto inpNode = root.getChild("OutlierInpainting");
	doInpainting = inpNode ? inpNode.getBoolValue() : false;
	auto ffNode = root.getChild("FullFrameFiltering");
	doFullFrameFiltering = ffNode ? ffNode.getBoolValue() : false;
	if (gui) {
		if (auto* ceilSlider = gui->getSlider("Ceiling")) {
			suppressGuiEvents = true;
			ceilSlider->setValue(0);
			suppressGuiEvents = false;
		}
	}
	updateStatusGUI();
    return true;
}

bool KinectProjector::saveSettings()
{
    string settingsFile = "settings/kinectProjectorSettings.xml";
    ensureParentDirectory(settingsFile, true);

    ofRectangle roiToSave = kinectROI;
    ofVec4f eqToSave = getPlaneEquation(basePlaneOffsetBack, basePlaneNormalBack);

    ofXml xml;
    auto root = xml.appendChild("KINECTSETTINGS");
    root.appendChild("kinectROI").set(formatRectangle(roiToSave));
    root.appendChild("basePlaneComputed").set(basePlaneComputed);
    root.appendChild("basePlaneNormalBack").set(formatVec3(basePlaneNormalBack));
    root.appendChild("basePlaneOffsetBack").set(formatVec3(basePlaneOffsetBack));
    root.appendChild("basePlaneEq").set(formatVec4(eqToSave));
    root.appendChild("maxOffsetBack").set(formatFloat(maxOffsetBack));
    root.appendChild("spatialFiltering").set(spatialFiltering);
    root.appendChild("followBigChanges").set(followBigChanges);
    root.appendChild("numAveragingSlots").set(numAveragingSlots);
	root.appendChild("OutlierInpainting").set(doInpainting);
	root.appendChild("FullFrameFiltering").set(doFullFrameFiltering);
	root.appendChild("Inverted").set(isInverted);
    bool ok = saveXmlAtomic(xml, settingsFile, true);
    if (!ok) {
        ofLogError("KinectProjector") << "Failed to save settings to " << ofToDataPath(settingsFile, true);
    }
    return ok;
}

void KinectProjector::ProcessChessBoardInput(ofxCvGrayscaleImage& image)
{
	CheckAndNormalizeKinectROI();

	unsigned char *imgD = image.getPixels().getData();
	if (!imgD || image.width <= 0 || image.height <= 0)
		return;
	unsigned char minV = 255;
	unsigned char maxV = 0;

	const int minX = std::clamp(static_cast<int>(kinectROI.getMinX()), 0, image.width - 1);
	const int maxX = std::clamp(static_cast<int>(kinectROI.getMaxX()), minX + 1, image.width);
	const int minY = std::clamp(static_cast<int>(kinectROI.getMinY()), 0, image.height - 1);
	const int maxY = std::clamp(static_cast<int>(kinectROI.getMaxY()), minY + 1, image.height);

	// Find min and max values inside ROI
	for (int y = minY; y < maxY; y++)
	{
		for (int x = minX; x < maxX; x++)
		{
			int idx = y* image.width + x;
			unsigned char val = imgD[idx];

			if (val > maxV)
				maxV = val;
			if (val < minV)
				minV = val;
		}
	}
	ofLogVerbose("KinectProjector") << "ProcessChessBoardInput(): Min " << (int)minV << " max " << (int)maxV;
	if (maxV <= minV)
		return;
	double scale = 255.0 / (maxV - minV);

	for (int y = 0; y < image.height; y++)
	{
		for (int x = 0; x < image.width; x++)
		{
			int idx = y* image.width + x;
			unsigned char val = imgD[idx];
			double newVal = (val - minV) * scale;
			newVal = std::min(newVal, 255.0);
			newVal = std::max(newVal, 0.0);

			imgD[idx] = (unsigned char)newVal;
		}
	}
	image.flagImageChanged();
}

void KinectProjector::CheckAndNormalizeKinectROI()
{
	kinectROI = ofRectangle(kinectROI.x, kinectROI.y, kinectROI.width, kinectROI.height);
	kinectROI.standardize();
	bool fixed = false;
	const float maxResX = std::max(2.0f, kinectRes.x);
	const float maxResY = std::max(2.0f, kinectRes.y);
	if (kinectROI.x < 0)
	{
		fixed = true;
		kinectROI.x = 0;
	}
	else if (kinectROI.x >= maxResX - 1)
	{
		fixed = true;
		kinectROI.x = 0;
	}
	if (kinectROI.y < 0)
	{
		fixed = true;
		kinectROI.y = 0;
	}
	else if (kinectROI.y >= maxResY - 1)
	{
		fixed = true;
		kinectROI.y = 0;
	}
	if (kinectROI.width < 1)
	{
		fixed = true;
		kinectROI.width = maxResX - kinectROI.x;
	}
	if (kinectROI.height < 1)
	{
		fixed = true;
		kinectROI.height = maxResY - kinectROI.y;
	}
	if (kinectROI.x + kinectROI.width > maxResX)
	{
		fixed = true;
		kinectROI.width = std::max(1.0f, maxResX - kinectROI.x);
	}
	if (kinectROI.y + kinectROI.height > maxResY)
	{
		fixed = true;
		kinectROI.height = std::max(1.0f, maxResY - kinectROI.y);
	}
	
	if (fixed)
		ofLogVerbose("KinectProjector") << "CheckAndNormalizeKinectROI(): Kinect ROI fixed since it was out of bounds";
}

void KinectProjector::SaveFilteredDepthImageDebug()
{
	SaveFilteredDepthImage();
}

bool KinectProjector::getBinaryLandImage(ofxCvGrayscaleImage& BinImg)
{
	if (!kinectOpened)
		return false;

	const auto& pix = FilteredDepthImage.getFloatPixelsRef();
	const float *imgData = pix.getData();
	if (!pix.isAllocated() || !imgData)
		return false;

	const int kw = static_cast<int>(kinectRes.x);
	const int kh = static_cast<int>(kinectRes.y);
	if (kw <= 0 || kh <= 0 || pix.size() < static_cast<size_t>(kw) * static_cast<size_t>(kh))
		return false;

	if (static_cast<int>(BinImg.getWidth()) != kw || static_cast<int>(BinImg.getHeight()) != kh)
	{
		BinImg.setUseTexture(false);
		BinImg.allocate(kw, kh);
	}
	unsigned char *binData = BinImg.getPixels().getData();
	if (!binData)
		return false;

	const float m00 = kinectWorldMatrix(0, 0);
	const float m03 = kinectWorldMatrix(0, 3);
	const float m11 = kinectWorldMatrix(1, 1);
	const float m13 = kinectWorldMatrix(1, 3);
	const float bx = basePlaneEq.x;
	const float by = basePlaneEq.y;
	const float bz = basePlaneEq.z;
	const float bw = basePlaneEq.w;

	for (int y = 0; y < kh; y++)
	{
		const float wyFactor = m11 * static_cast<float>(y) + m13;
		const float rowConst = by * wyFactor + bz;
		for (int x = 0; x < kw; x++)
		{
			const int IDX = y * kw + x;
			const float z = imgData[IDX];
			if (z <= 0.0f || z >= 3999.0f) {
				binData[IDX] = 0;
				continue;
			}
			const float wxFactor = m00 * static_cast<float>(x) + m03;
			const float H = -(bx * wxFactor * z + rowConst * z + bw);
			binData[IDX] = (H > 0.0f) ? 255 : 0;
		}
	}
	BinImg.flagImageChanged();

	return true;
}


ofRectangle KinectProjector::getProjectorActiveROI()
{
	ofRectangle projROI = ofRectangle(ofPoint(0, 0), ofPoint(projRes.x, projRes.y));

	//if (kinectOpened)
	//{

	//	ofVec2f a = worldCoordTokinectCoord(projCoordAndWorldZToWorldCoord(0, 0, basePlaneOffset.z));
	//	ofVec2f b = worldCoordTokinectCoord(projCoordAndWorldZToWorldCoord(projRes.x, 0, basePlaneOffset.z));
	//	ofVec2f c = worldCoordTokinectCoord(projCoordAndWorldZToWorldCoord(projRes.x, projRes.y, basePlaneOffset.z));
	//	ofVec2f d = worldCoordTokinectCoord(projCoordAndWorldZToWorldCoord(0, projRes.y, basePlaneOffset.z));
	//	float x1 = max(a.x, d.x);
	//	float x2 = min(b.x, c.x);
	//	float y1 = max(a.y, b.y);
	//	float y2 = min(c.y, d.y);

	//	ofVec2f UL = kinectCoordToProjCoord(x1, y1, basePlaneOffset.z);
	//	ofVec2f LR = kinectCoordToProjCoord(x2, y2, basePlaneOffset.z);
	//	projROI = ofRectangle(ofPoint(UL.x, UL.y), ofPoint(LR.x, LR.y));
	//	projROI.standardize();
	//}

	return projROI;
}

void KinectProjector::SaveFilteredDepthImage()
{
	std::string rawValOutKC = ofToDataPath(DebugFileOutDir + "RawValsKinectCoords.txt", true);
	std::string rawValOutWC = ofToDataPath(DebugFileOutDir + "RawValsWorldCoords.txt", true);
	std::string rawValOutHM = ofToDataPath(DebugFileOutDir + "RawValsHM.txt", true);
	std::string BinOutName  = DebugFileOutDir + "RawBinImg.png";
	std::string DepthOutName = DebugFileOutDir + "RawDepthImg.png";
	ensureParentDirectory(rawValOutKC, false);

	std::ofstream fostKC(rawValOutKC.c_str());
	std::ofstream fostWC(rawValOutWC.c_str());
	std::ofstream fostHM(rawValOutHM.c_str());

	float *imgData = FilteredDepthImage.getFloatPixelsRef().getData();
	if (!imgData)
		return;

	ofxCvFloatImage temp;
	temp.setUseTexture(false);
	temp.setFromPixels(imgData, kinectRes.x, kinectRes.y);
	temp.setNativeScale(FilteredDepthImage.getNativeScaleMin(), FilteredDepthImage.getNativeScaleMax());
	temp.convertToRange(0, 1);
	ofxCvGrayscaleImage temp2;
	temp2.setUseTexture(false);
	temp2.setFromPixels(temp.getFloatPixelsRef());
	ofSaveImage(temp2.getPixels(), DepthOutName);

	ofxCvGrayscaleImage BinImg;
	BinImg.setUseTexture(false);
	BinImg.allocate(kinectRes.x, kinectRes.y);
	unsigned char *binData = BinImg.getPixels().getData();

	for (int y = 0; y < kinectRes.y; y++)
	{
		for (int x = 0; x < kinectRes.x; x++)
		{
			int IDX = y * kinectRes.x + x;
			double val = imgData[IDX];
			
			fostKC << val << std::endl;

			// Kinect coords
			ofVec4f kc = ofVec4f(x, y, val, 1);

			// World coords
			ofVec4f wc = kinectWorldMatrix*kc*kc.z;
			fostWC << wc.x << " " << wc.y << " " << wc.z << std::endl;

			float H = elevationAtKinectCoord(x, y);
			fostHM << H << std::endl;

			unsigned char BinOut = (H > 0) ? 255 : 0;

			binData[IDX] = BinOut;
		}
	}

	ofSaveImage(BinImg.getPixels(), BinOutName);
}

void KinectProjector::SaveKinectColorImage()
{
	std::string ColourOutName = DebugFileOutDir + "RawColorImage.png";
	std::string MedianOutName = DebugFileOutDir + "TemporalFilteredImage.png";
	ensureParentDirectory(ColourOutName, true);
	ofSaveImage(kinectColorImage.getPixels(), ColourOutName);

	if (TemporalFrameFilter.isValid())
	{
		unsigned char* filteredPixels = nullptr;
		if (TemporalFilteringType == 0)
			filteredPixels = TemporalFrameFilter.getMedianFilteredImage();
		else if (TemporalFilteringType == 1)
			filteredPixels = TemporalFrameFilter.getAverageFilteredColImage();

		if (filteredPixels && kinectColorImage.width > 0 && kinectColorImage.height > 0)
		{
			ofxCvGrayscaleImage tempImage;
			tempImage.setUseTexture(false);
			tempImage.setFromPixels(filteredPixels, kinectColorImage.width, kinectColorImage.height);
			ofSaveImage(tempImage.getPixels(), MedianOutName);
		}
	}

}



