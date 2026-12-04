/***********************************************************************
KinectGrabber - KinectGrabber takes care of the communication with
the kinect and the filtering of depth frame.
Copyright (c) 2016 Thomas Wolf

--- Adapted from FrameFilter of the Augmented Reality Sandbox
Copyright (c) 2012-2015 Oliver Kreylos

This file is part of the Magic Sand.

The Magic Sand is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The Magic Sand is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.
***********************************************************************/

#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <vector>
#include "ofMain.h"
#include "ofxOpenCv.h"
#include "ofxCv.h"
#include "ofxKinect.h"

#include "Utils.h"

struct KinectFrame {
    ofFloatPixels filtered;
    ofPixels colored;
    bool hasColor = false;
    std::vector<ofVec2f> gradient;
};

class KinectGrabber: public ofThread {
public:
	typedef unsigned short RawDepth; // Data type for raw depth values
	typedef float FilteredDepth; // Data type for filtered depth values

	KinectGrabber();
	~KinectGrabber();
    void start();
    void stop();
    void performInThread(std::function<void(KinectGrabber&)> action);
    bool setup();
	bool openKinect();
	void setupFramefilter(int gradFieldresolution, float newMaxOffset, ofRectangle ROI, bool spatialFilter, bool followBigChange, int numAveragingSlots);
    void initiateBuffers(void); // Reinitialise buffers
    void resetBuffers(void);
    
    ofVec3f getStatBuffer(int x, int y);
    float getAveragingBuffer(int x, int y, int slotNum);
    float getValidBuffer(int x, int y);
    
    void setFollowBigChange(bool newfollowBigChange);
    void setKinectROI(ofRectangle skinectROI);
    void setAveragingSlotsNumber(int snumAveragingSlots);
    void setGradFieldResolution(int sgradFieldresolution);
    
    void decStoredframes(){
        int expected = storedframes.load();
        while (expected > 0 && !storedframes.compare_exchange_weak(expected, expected - 1)) {}
    }
    
    bool isImageStabilized(){
        return firstImageReady.load() && pendingThreadActions.load() == 0;
    }

    bool isKinectOpened() const {
        return kinectOpened.load();
    }

    bool isKinectStalled() const {
        return kinectStalled.load();
    }
    
    bool isFrameNew(){
        return newFrame.load();
    }
    
    ofVec2f getKinectSize(){
        return ofVec2f(width, height);
    }
    
    float getRawDepthAt(int x, int y){
        std::lock_guard<std::mutex> lock(rawDepthLock);
        const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height);
        if (x < 0 || y < 0 || static_cast<unsigned int>(x) >= width || static_cast<unsigned int>(y) >= height
            || !kinectDepthImage.isAllocated() || kinectDepthImage.size() < expected) {
            return 0.0f;
        }
        return kinectDepthImage.getData()[static_cast<size_t>(y) * width + static_cast<size_t>(x)];
    }

    void setColorEnabled(bool enabled) {
        colorEnabled.store(enabled);
    }

    bool isColorEnabled() const {
        return colorEnabled.load();
    }
    
	ofMatrix4x4 getWorldMatrix();
    
    int getNumAveragingSlots(){
        return numAveragingSlots;
    }
    
    void setMaxOffset(float newMaxOffset){
        maxOffset = ofClamp(newMaxOffset, 0.0f, initialValue - 1.0f);
    }
    
    void setSpatialFiltering(bool newspatialFilter){
        spatialFilter = newspatialFilter;
    }
    
	void setInPainting(bool inp)
	{
		doInPaint = inp;
	}

	// Should the entire frame be filtered and thereby ignoring the KinectROI
	void setFullFrameFiltering(bool ff, ofRectangle ROI);

	ofThreadChannel<KinectFrame> frames;
    
private:
	void threadedFunction() override;
    void reinitKinect();
    void drainChannels();
    void filter();
    bool isInsideROI(int x, int y); // test is x, y is inside ROI
    void applySpaceFilter();
    void updateGradientField();
    ofMatrix4x4 computeWorldMatrix(bool opened);
    
	// A simple inpainting algorithm to remove outliers in the depth
	// Since the shader has no way of filtering outliers (0 and 4000 values mainly) it creates visual artifacts if they are not 
	// removed prior to the shader pass
	void applySimpleOutlierInpainting();
	float findInpaintValue(float *data, int x, int y);
	double ROIAverageValue = 0;
	int setToLocalAvg = 0;
	int setToGlobalAvg = 0;


	std::atomic<bool> newFrame;
    bool bufferInitiated;
    std::atomic<bool> firstImageReady;
    std::atomic<int> storedframes;
    
    // Thread lambda functions (actions)
	std::vector<std::function<void(KinectGrabber&)> > actions;
	std::mutex actionsLock;
	std::atomic<int> pendingThreadActions;
    
    // Kinect parameters
	std::atomic<bool> kinectOpened;
    std::atomic<bool> kinectStalled;
    std::atomic<bool> colorEnabled;
    mutable std::mutex rawDepthLock;
    std::mutex worldMatrixLock;
    ofMatrix4x4 cachedWorldMatrix;
    ofxKinect               kinect;
    unsigned int width, height; // Width and height of kinect frames
	int minX, maxX; // , ROIwidth; // ROI definition
	int minY, maxY; //, ROIheight;
    
    // General buffers
    ofShortPixels     kinectDepthImage;
    ofFloatPixels filteredframe;
    std::vector<ofVec2f> gradField;
    std::vector<float> inpaintScratch;
    
    // Filtering buffers
	std::vector<float> averagingBuffer; // Buffer to calculate running averages of each pixel's depth value
	std::vector<double> statBuffer; // Buffer retaining the running counts, sums, and sum-of-squares (double prevents drift)
	std::vector<float> validBuffer; // Buffer holding the most recent stable depth value for each pixel
    
    // Gradient computation variables
    int gradFieldcols, gradFieldrows;
    int gradFieldresolution;           //Resolution of grid relative to window width and height in pixels
    float maxgradfield, depthrange;
    
    // Frame filter parameters
	int numAveragingSlots; // Number of slots in each pixel's averaging buffer
	int averagingSlotIndex; // Index of averaging slot in which to store the next frame's depth values
	unsigned int minNumSamples; // Minimum number of valid samples needed to consider a pixel stable
	float maxVariance; // Maximum variance to consider a pixel stable
    float initialValue;
 //   float outsideROIValue;
	float hysteresis; // Amount by which a new filtered value has to differ from the current value to update the display
    bool followBigChange;
    float bigChange; // Amount of change over which the averaging slot is reset to new value
//	float instableValue; // Value to assign to instable pixels if retainValids is false
	bool spatialFilter; // Flag whether to apply a spatial filter to time-averaged depth values
    float maxOffset;
    
    int minInitFrame; // Minimal number of frame to consider the kinect initialized
    int currentInitFrame;

	bool doInPaint;

	bool doFullFrameFiltering;
};
