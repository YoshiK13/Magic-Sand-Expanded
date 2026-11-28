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

#include "KinectGrabber.h"
#include "ofConstants.h"
#include <algorithm>
#include <cmath>

KinectGrabber::KinectGrabber()
:newFrame(true),
bufferInitiated(false),
firstImageReady(false),
storedframes(0),
pendingThreadActions(0),
kinectOpened(false),
kinectStalled(false),
colorEnabled(true),
width(640),
height(480),
minX(0),
maxX(640),
minY(0),
maxY(480),
gradFieldcols(64),
gradFieldrows(48),
gradFieldresolution(10),
maxgradfield(1000.0f),
depthrange(0.0f),
numAveragingSlots(15),
averagingSlotIndex(0),
minNumSamples(8),
maxVariance(4.0f),
initialValue(4000.0f),
hysteresis(0.5f),
followBigChange(false),
bigChange(10.0f),
spatialFilter(true),
maxOffset(0.0f),
minInitFrame(60),
currentInitFrame(0),
doInPaint(false),
doFullFrameFiltering(false)
{
}

KinectGrabber::~KinectGrabber(){
    stopThread();
    waitForThread(true);
}

/// Start the thread.
void KinectGrabber::start(){
    startThread(true);
}

/// Signal the thread to stop.  After calling this method,
/// isThreadRunning() will return false and the while loop will stop
/// next time it has the chance to.
void KinectGrabber::stop(){
    stopThread();
}

bool KinectGrabber::setup(){
	// settings and defaults
	storedframes.store(0);
	ROIAverageValue = 0;
	setToGlobalAvg = 0;
	setToLocalAvg = 0;
	doInPaint = false;
	doFullFrameFiltering = false;

	kinect.init(false, true, false);
	kinect.setRegistration(true); // To have correspondance between RGB and depth images
	kinect.setUseTexture(false);
	width = static_cast<unsigned int>(std::max(1, static_cast<int>(kinect.getWidth())));
	height = static_cast<unsigned int>(std::max(1, static_cast<int>(kinect.getHeight())));

	kinectDepthImage.allocate(width, height, 1);
    filteredframe.allocate(width, height, 1);
    kinectColorImage.allocate(width, height);
    kinectColorImage.setUseTexture(false);
	return openKinect();
}

void KinectGrabber::reinitKinect() {
	kinect.close();
	kinect.clear();
	kinect.init(false, true, false);
	kinect.setRegistration(true);
	kinect.setUseTexture(false);
}

void KinectGrabber::drainChannels() {
	ofFloatPixels tmpFiltered;
	while (filtered.tryReceive(tmpFiltered)) {}
	ofPixels tmpColored;
	while (colored.tryReceive(tmpColored)) {}
	std::vector<ofVec2f> tmpGrad;
	while (gradient.tryReceive(tmpGrad)) {}
	storedframes.store(0);
}

bool KinectGrabber::openKinect() {
	bool opened = kinect.open();
	kinectOpened.store(opened);
	if (opened) {
		kinectStalled.store(false);
		ofMatrix4x4 mat = computeWorldMatrix();
		std::lock_guard<std::mutex> lock(worldMatrixLock);
		cachedWorldMatrix = mat;
	}
	return opened;
}

void KinectGrabber::setupFramefilter(int sgradFieldresolution, float newMaxOffset, ofRectangle ROI, bool sspatialFilter, bool sfollowBigChange, int snumAveragingSlots) {
    gradFieldresolution = std::max(1, sgradFieldresolution);
    ofLogVerbose("kinectGrabber") << "setupFramefilter(): Gradient Field resolution: " << gradFieldresolution;
    gradFieldcols = std::max(1u, width / static_cast<unsigned int>(gradFieldresolution));
    ofLogVerbose("kinectGrabber") << "setupFramefilter(): Width: " << width << " Gradient Field Cols: " << gradFieldcols;
    gradFieldrows = std::max(1u, height / static_cast<unsigned int>(gradFieldresolution));
    ofLogVerbose("kinectGrabber") << "setupFramefilter(): Height: " << height << " Gradient Field Rows: " << gradFieldrows;
    
    spatialFilter = sspatialFilter;
    followBigChange = sfollowBigChange;
    numAveragingSlots = std::max(1, snumAveragingSlots);
    minNumSamples = (numAveragingSlots+1)/2;
    maxOffset = newMaxOffset;

    //Framefilter default parameters
    maxVariance = 4 ;
    hysteresis = 0.5f ;
    bigChange = 10.0f ;
    maxgradfield = 1000;
    initialValue = 4000;
    minInitFrame = 60;
    
    //Setup ROI (also initializes/resets buffers once)
    setKinectROI(ROI);
}

void KinectGrabber::initiateBuffers(void){
	drainChannels();
	filteredframe.set(0);

    const size_t totalPixels = static_cast<size_t>(height) * static_cast<size_t>(width);
    const size_t slotCount = static_cast<size_t>(std::max(1, numAveragingSlots));
    averagingBuffer.assign(slotCount * totalPixels, initialValue);
    averagingSlotIndex=0;
    
    /* Initialize the statistics buffer: */
    statBuffer.assign(totalPixels * 3, 0.0f);
    
    /* Initialize the valid buffer: */
    validBuffer.assign(totalPixels, initialValue);
    
    /* Initialize the gradient field buffer: */
    gradFieldcols = std::max(1u, width / static_cast<unsigned int>(std::max(1, gradFieldresolution)));
    gradFieldrows = std::max(1u, height / static_cast<unsigned int>(std::max(1, gradFieldresolution)));
    gradField.assign(static_cast<size_t>(gradFieldcols) * static_cast<size_t>(gradFieldrows), ofVec2f(0));
    
    bufferInitiated = true;
    currentInitFrame = 0;
    firstImageReady.store(false);
}

void KinectGrabber::resetBuffers(void){
    bufferInitiated = false;
    initiateBuffers();
}

void KinectGrabber::threadedFunction() {
    float lastOpenTry = ofGetElapsedTimef();
    float lastFrameTime = ofGetElapsedTimef();
    float retryInterval = 3.0f;
    bool gotFirstFrameAfterOpen = false;

	while(isThreadRunning()) {
        std::vector<std::function<void(KinectGrabber&)>> pendingActions;
        {
            std::lock_guard<std::mutex> lock(actionsLock);
            pendingActions.swap(this->actions);
        }
        if (!pendingActions.empty()) {
            for (auto & action : pendingActions) {
                action(*this);
            }
            pendingThreadActions.fetch_sub(static_cast<int>(pendingActions.size()));
        }

        const float now = ofGetElapsedTimef();
        if (!kinectOpened.load()) {
            if (now - lastOpenTry >= retryInterval) {
                lastOpenTry = now;
                reinitKinect();
                if (openKinect()) {
                    ofLogNotice("KinectGrabber") << "Kinect device opened successfully inside grabber thread.";
                    retryInterval = 3.0f;
                    gotFirstFrameAfterOpen = false;
                    lastFrameTime = now;
                    resetBuffers();
                } else {
                    retryInterval = std::min(8.0f, retryInterval + 1.5f);
                }
            }
            ofSleepMillis(50);
            continue;
        }
        
        kinect.update();
        if(kinect.isFrameNew()){
            gotFirstFrameAfterOpen = true;
            lastFrameTime = now;
            kinectStalled.store(false);
            {
                std::lock_guard<std::mutex> lock(rawDepthLock);
                kinectDepthImage = kinect.getRawDepthPixels();
            }
            filter();
            filteredframe.setImageType(OF_IMAGE_GRAYSCALE);
            updateGradientField();

            const bool needColor = colorEnabled.load();
            if (needColor) {
                kinectColorImage.setFromPixels(kinect.getPixels());
            }

            if (storedframes.load() == 0)
            {
                // Claim the frame slot and publish auxiliary channels before filtered,
                // because the main thread consumes filtered first and then clears storedframes.
                storedframes.store(1);
                gradient.send(gradField);
                if (needColor) {
                    colored.send(kinectColorImage.getPixels());
                }
                // Send explicit copy last so dependent channels are already queued.
                filtered.send(filteredframe);
            }
        } else {
            // Watchdog: allow extra startup time for K4W 1473 firmware upload, then recover on stalls
            const float stallTimeout = gotFirstFrameAfterOpen ? 5.0f : 12.0f;
            if (now - lastFrameTime > stallTimeout) {
                ofLogWarning("KinectGrabber") << "Kinect stream stalled (>" << stallTimeout
                                              << "s without frames). Reinitializing USB device for recovery...";
                reinitKinect();
                drainChannels();
                kinectOpened.store(false);
                kinectStalled.store(true);
                gotFirstFrameAfterOpen = false;
                lastOpenTry = now;
                retryInterval = 3.0f;
            } else {
                // Prevent 100% CPU spin-loop competing with libfreenect USB transfers
                ofSleepMillis(2);
            }
        }
    }

    if (kinectOpened.load()) {
        kinect.close();
        kinectOpened.store(false);
    }
}

void KinectGrabber::performInThread(std::function<void(KinectGrabber&)> action) {
    std::lock_guard<std::mutex> lock(actionsLock);
    pendingThreadActions.fetch_add(1);
    this->actions.push_back(action);
}

void KinectGrabber::filter()
{
	if (bufferInitiated && numAveragingSlots < 2)
	{
		// Just copy raw kinect data
		const RawDepth* inputFramePtr = static_cast<const RawDepth*>(kinectDepthImage.getData());
		float* filteredFramePtr = filteredframe.getData();
		if (!inputFramePtr || !filteredFramePtr) return;

		inputFramePtr += minY*width;  // We only scan kinect ROI
		filteredFramePtr += minY*width;

		for (unsigned int y = minY; y < static_cast<unsigned int>(maxY); ++y)
		{
			inputFramePtr += minX;
			filteredFramePtr += minX;

			for (unsigned int x = minX; x < static_cast<unsigned int>(maxX); ++x, ++inputFramePtr, ++filteredFramePtr)
			{
				float newVal = static_cast<float>(*inputFramePtr);
				*filteredFramePtr = newVal;
			}
			inputFramePtr += width - maxX;
			filteredFramePtr += width - maxX;
		}

		if (doInPaint)
		{
			applySimpleOutlierInpainting();
		}

		if (spatialFilter)
		{
			applySpaceFilter();
		}
	}
	else if (bufferInitiated)
    {
        const RawDepth* inputFramePtr = static_cast<const RawDepth*>(kinectDepthImage.getData());
        float* filteredFramePtr = filteredframe.getData();
        if (!inputFramePtr || !filteredFramePtr || averagingBuffer.empty() || statBuffer.empty() || validBuffer.empty()) return;

        float* averagingBufferPtr = averagingBuffer.data() + static_cast<size_t>(averagingSlotIndex) * height * width;
        float* statBufferPtr = statBuffer.data();
        float* validBufferPtr = validBuffer.data();
        
        inputFramePtr += minY*width;  // We only scan kinect ROI
        averagingBufferPtr += minY*width;
        statBufferPtr += minY*width*3;
        validBufferPtr += minY*width;
        filteredFramePtr += minY*width;

		for(unsigned int y=minY ; y<static_cast<unsigned int>(maxY) ; ++y)
        {
            inputFramePtr += minX;
            averagingBufferPtr += minX;
            statBufferPtr += minX*3;
            validBufferPtr += minX;
            filteredFramePtr += minX;
            for(unsigned int x=minX ; x<static_cast<unsigned int>(maxX) ; ++x,++inputFramePtr,++averagingBufferPtr,statBufferPtr+=3,++validBufferPtr,++filteredFramePtr)
            {
                float newVal = static_cast<float>(*inputFramePtr);
                float oldVal = *averagingBufferPtr;
                
				if(newVal > maxOffset)//we are under the ceiling plane
                {
                    *averagingBufferPtr = newVal; // Store the value
                    bool didBigChangeReset = false;
                    if (followBigChange && statBufferPtr[0] > 0){ // Follow big changes
                        float oldFiltered = statBufferPtr[1]/statBufferPtr[0]; // Compare newVal with average
                        if(oldFiltered-newVal >= bigChange || newVal-oldFiltered >= bigChange)
                        {
                            float* aaveragingBufferPtr;
                            for (int i = 0; i < numAveragingSlots; i++){ // update all averaging slots
                                aaveragingBufferPtr = averagingBuffer.data() + static_cast<size_t>(i)*height*width + y*width +x;
                                *aaveragingBufferPtr = newVal;
                            }
                            statBufferPtr[0] = static_cast<float>(numAveragingSlots); //Update statistics
                            statBufferPtr[1] = newVal*numAveragingSlots;
                            statBufferPtr[2] = newVal*newVal*numAveragingSlots;
                            didBigChangeReset = true;
                        }
                    }
                    if (!didBigChangeReset)
                    {
                        /* Update the pixel's statistics: */
                        ++statBufferPtr[0]; // Number of valid samples
                        statBufferPtr[1] += newVal; // Sum of valid samples
                        statBufferPtr[2] += newVal*newVal; // Sum of squares of valid samples
                        
                        /* Check if the previous value in the averaging buffer was not initiated */
                        if(oldVal != initialValue)
                        {
                            --statBufferPtr[0]; // Number of valid samples
                            statBufferPtr[1] -= oldVal; // Sum of valid samples
                            statBufferPtr[2] -= oldVal * oldVal; // Sum of squares of valid samples
                        }
                    }
                }
                // Check if the pixel is "stable": */
                if(statBufferPtr[0] >= minNumSamples &&
                   statBufferPtr[2]*statBufferPtr[0] <= maxVariance*statBufferPtr[0]*statBufferPtr[0] + statBufferPtr[1]*statBufferPtr[1])
                {
                    /* Check if the new running mean is outside the previous value's envelope: */
                    float newFiltered = statBufferPtr[1]/statBufferPtr[0];
                    if(std::abs(newFiltered-*validBufferPtr) >= hysteresis)
                    {
                        /* Set the output pixel value to the depth-corrected running mean: */
                        *filteredFramePtr = *validBufferPtr = newFiltered;
                    } else {
                        /* Leave the pixel at its previous value: */
                        *filteredFramePtr = *validBufferPtr;
                    }
                }
                *filteredFramePtr = *validBufferPtr;
			}
            inputFramePtr += width-maxX;
            averagingBufferPtr += width-maxX;
            statBufferPtr += (width-maxX)*3;
            validBufferPtr += width-maxX;
            filteredFramePtr += width-maxX;
        }

        /* Go to the next averaging slot: */
        if(++averagingSlotIndex==numAveragingSlots)
            averagingSlotIndex=0;
        
        if (!firstImageReady.load()){
            currentInitFrame++;
            if(currentInitFrame > minInitFrame)
                firstImageReady.store(true);
        }
        
		if (doInPaint)
		{
			applySimpleOutlierInpainting();
		}

        /* Apply a spatial filter if requested: */
        if(spatialFilter)
        {
            applySpaceFilter();
        }
	}
}

void KinectGrabber::setFullFrameFiltering(bool ff, ofRectangle ROI)
{
	doFullFrameFiltering = ff;
	if (ff)
	{
		setKinectROI(ofRectangle(0, 0, width, height));
	}
	else 
	{
		setKinectROI(ROI);
		float *data = filteredframe.getData();
		if (!data) return;

		// Clear all pixels outside ROI
		for (unsigned int y = 0; y < height; y++)
		{
			for (unsigned int x = 0; x < width; x++)
			{
				if (static_cast<int>(y) < minY || static_cast<int>(y) >= maxY || static_cast<int>(x) < minX || static_cast<int>(x) >= maxX)
				{
					int idx = y * width + x;
					data[idx] = 0;
				}
			}
		}

	}
}

void KinectGrabber::applySpaceFilter()
{
    const int roiWidth = maxX - minX;
    const int roiHeight = maxY - minY;
    if (roiWidth < 3 || roiHeight < 3 || !filteredframe.isAllocated()) {
        return;
    }

    float *baseData = filteredframe.getData();
    if (!baseData) return;

    for(int filterPass=0; filterPass<2; ++filterPass)
    {
		// Pointer to first pixel of ROI
		float *ptrOffset = baseData + static_cast<size_t>(minY) * width + minX;

        // Low-pass filter the values in the ROI
		// First a vertical pass across each column inside ROI
        for(int x = 0; x < roiWidth; ++x)
        {
			// Pointer to current column top inside ROI
            float* colPtr = ptrOffset + x;
			float lastVal = *colPtr;

            // Top border pixel
            *colPtr = (colPtr[0]*2.0f + colPtr[width]) / 3.0f;
            colPtr += width;
            
            // Filter the interior pixels in the column
            for(int y = minY + 1; y < maxY - 1; ++y, colPtr += width)
            {
				float nextLastVal = *colPtr;
                *colPtr=(lastVal + colPtr[0]*2.0f + colPtr[width])*0.25f;
				lastVal = nextLastVal; // To avoid using already updated pixels
            }
            
            // Filter the last pixel in the column: 
            *colPtr=(lastVal + colPtr[0] * 2.0f)/3.0f;
        }

		// Then a horizontal pass across each row inside ROI
        for(int y = 0; y < roiHeight; ++y)
        {
			// Pointer to current row start inside ROI
			float* rowPtr = ptrOffset + static_cast<size_t>(y) * width;
			
			// Filter the first pixel in the row: 
            float lastVal=*rowPtr;
            *rowPtr=(rowPtr[0]*2.0f + rowPtr[1]) / 3.0f;
            rowPtr++;
       
            // Filter the interior pixels in the row: 
            for(int x = minX + 1; x < maxX - 1; ++x, ++rowPtr)
            {
                float nextLastVal=*rowPtr;
                *rowPtr=(lastVal+rowPtr[0]*2.0f+rowPtr[1])*0.25f;
                lastVal=nextLastVal;
            }
            
            // Filter the last pixel in the row: 
            *rowPtr=(lastVal+rowPtr[0]*2.0f)/3.0f;
        }
    }
}

void KinectGrabber::updateGradientField()
{
    if (gradField.size() != static_cast<size_t>(gradFieldcols) * static_cast<size_t>(gradFieldrows)) {
        return;
    }
    int ind = 0;
    float gx;
    float gy;
    int gvx, gvy;
    float lgth = 0;
    float* filteredFramePtr=filteredframe.getData();
    if (!filteredFramePtr) return;

    for(int y=0;y<gradFieldrows;++y) {
        for(int x=0;x<gradFieldcols;++x) {
            if (isInsideROI(x*gradFieldresolution, y*gradFieldresolution) && isInsideROI((x+1)*gradFieldresolution, (y+1)*gradFieldresolution)
                && (x*gradFieldresolution + gradFieldresolution - 1) < static_cast<int>(width)
                && (y*gradFieldresolution + gradFieldresolution - 1) < static_cast<int>(height)){
                gx = 0;
                gvx = 0;
                gy = 0;
                gvy = 0;
                for (int i=0; i<gradFieldresolution; i++) {
                    ind = y*gradFieldresolution*width+i*width+x*gradFieldresolution;
                    if (filteredFramePtr[ind]!= 0 && filteredFramePtr[ind+gradFieldresolution-1]!=0){
                        gvx+=1;
                        gx+=filteredFramePtr[ind]-filteredFramePtr[ind+gradFieldresolution-1];
                    }
                    ind = y*gradFieldresolution*width+i+x*gradFieldresolution;
                    if (filteredFramePtr[ind]!= 0 && filteredFramePtr[ind+(gradFieldresolution-1)*width]!=0){
                        gvy+=1;
                        gy+=filteredFramePtr[ind]-filteredFramePtr[ind+(gradFieldresolution-1)*width];
                    }
                }
                if (gvx !=0 && gvy !=0)
                    gradField[y*gradFieldcols+x]=ofVec2f(gx/gradFieldresolution/gvx, gy/gradFieldresolution/gvy);
                if (gradField[y*gradFieldcols+x].length() > maxgradfield){
                    gradField[y*gradFieldcols+x].scale(maxgradfield);
                    lgth+=1;
                }
            } else {
                gradField[y*gradFieldcols+x] = ofVec2f(0);
            }
        }
    }
}


float KinectGrabber::findInpaintValue(float *data, int x, int y)
{
	int sideLength = 5;

	// We do not search outside ROI
	int tminx = std::max(0, std::max(minX, x - sideLength));
	int tmaxx = std::min(static_cast<int>(width), std::min(maxX, x + sideLength));
	int tminy = std::max(0, std::max(minY, y - sideLength));
	int tmaxy = std::min(static_cast<int>(height), std::min(maxY, y + sideLength));

	int samples = 0;
	double sumval = 0;
	for (int iy = tminy; iy < tmaxy; iy++)
	{
		for (int ix = tminx; ix < tmaxx; ix++)
		{
			int idx = iy * width + ix;
			float val = data[idx];
			if (val != 0 && val != initialValue)
			{
				samples++;
				sumval += val;
			}
		}
	}
	// No valid samples found in neighborhood
	if (samples == 0)
		return 0;

	return static_cast<float>(sumval / samples);
}

void KinectGrabber::applySimpleOutlierInpainting()
{
	float *data = filteredframe.getData();
	if (!data) return;

	// Estimate overall average inside ROI
	int samples = 0;
	ROIAverageValue = 0;
	for (int y = minY; y < maxY; y++)
	{
		for (int x = minX; x < maxX; x++)
		{
			int idx = y * width + x;
			float val = data[idx];
			if (val != 0 && val != initialValue)
			{
				samples++;
				ROIAverageValue += val;
			}
		}
	}
	// No valid samples found in ROI - avoid division by zero
	if (samples == 0) {
		ROIAverageValue = initialValue;
	} else {
		ROIAverageValue /= samples;
	}

	setToLocalAvg = 0;
	setToGlobalAvg = 0;
	// Filter ROI
	for (unsigned int y = static_cast<unsigned int>(std::max<int>(0, minY - 2)); y < static_cast<unsigned int>(std::min<int>(static_cast<int>(height), maxY + 2)); y++)
	{
		for (unsigned int x = static_cast<unsigned int>(std::max<int>(0, minX - 2)); x < static_cast<unsigned int>(std::min<int>(static_cast<int>(width), maxX + 2)); x++)
		{
			int idx = y * width + x;
			float val = data[idx];

			if (val == 0 || val == initialValue)
			{
				float newval = findInpaintValue(data, static_cast<int>(x), static_cast<int>(y));
				if (newval == 0)
				{
					newval = static_cast<float>(ROIAverageValue);
					setToGlobalAvg++;
				}
				else
				{
					setToLocalAvg++;
				}
				data[idx] = newval;
			}
		}
	}
}

bool KinectGrabber::isInsideROI(int x, int y){
    if (x<minX||x>maxX||y<minY||y>maxY)
        return false;
    return true;
}

void KinectGrabber::setKinectROI(ofRectangle ROI){
	if (doFullFrameFiltering)
	{
		minX = 0;
		maxX = static_cast<int>(width);
		minY = 0;
		maxY = static_cast<int>(height);
	}
	else
	{ // we extend a bit beyond the border - to get data here as well due to shader issues
		minX = static_cast<int>(ROI.getMinX()) - 2;
		maxX = static_cast<int>(ROI.getMaxX()) + 2;
		minY = static_cast<int>(ROI.getMinY()) - 2;
		maxY = static_cast<int>(ROI.getMaxY()) + 2;
		
		minX = std::max<int>(0, minX);
		maxX = std::min<int>(maxX, static_cast<int>(width));
		minY = std::max<int>(0, minY);
		maxY = std::min<int>(maxY, static_cast<int>(height));
	}
    resetBuffers();
}

void KinectGrabber::setAveragingSlotsNumber(int snumAveragingSlots){
    numAveragingSlots = std::max(1, snumAveragingSlots);
    minNumSamples=(numAveragingSlots+1)/2;
    resetBuffers();
}

void KinectGrabber::setGradFieldResolution(int sgradFieldresolution){
    gradFieldresolution = std::max(1, sgradFieldresolution);
    gradFieldcols = std::max(1u, width / static_cast<unsigned int>(gradFieldresolution));
    gradFieldrows = std::max(1u, height / static_cast<unsigned int>(gradFieldresolution));
    resetBuffers();
}

void KinectGrabber::setFollowBigChange(bool newfollowBigChange){
    followBigChange = newfollowBigChange;
    resetBuffers();
}

ofVec3f KinectGrabber::getStatBuffer(int x, int y){
    if (x < 0 || y < 0 || static_cast<unsigned int>(x) >= width || static_cast<unsigned int>(y) >= height || statBuffer.empty()) {
        return ofVec3f(0);
    }
    const size_t idx = 3 * (static_cast<size_t>(x) + static_cast<size_t>(y) * width);
    return ofVec3f(statBuffer[idx], statBuffer[idx + 1], statBuffer[idx + 2]);
}

float KinectGrabber::getAveragingBuffer(int x, int y, int slotNum){
    if (x < 0 || y < 0 || static_cast<unsigned int>(x) >= width || static_cast<unsigned int>(y) >= height
        || slotNum < 0 || slotNum >= numAveragingSlots || averagingBuffer.empty()) {
        return initialValue;
    }
    const size_t idx = static_cast<size_t>(slotNum) * height * width + (static_cast<size_t>(x) + static_cast<size_t>(y) * width);
    return averagingBuffer[idx];
}

float KinectGrabber::getValidBuffer(int x, int y){
    if (x < 0 || y < 0 || static_cast<unsigned int>(x) >= width || static_cast<unsigned int>(y) >= height || validBuffer.empty()) {
        return initialValue;
    }
    return validBuffer[static_cast<size_t>(x) + static_cast<size_t>(y) * width];
}

ofMatrix4x4 KinectGrabber::computeWorldMatrix() {
	auto mat = ofMatrix4x4();
	if (kinectOpened.load()) {
		ofVec3f a = kinect.getWorldCoordinateAt(0, 0, 1);// Trick to access kinect internal parameters without having to modify ofxKinect
		ofVec3f b = kinect.getWorldCoordinateAt(1, 1, 1);
		ofLogVerbose("kinectGrabber") << "computeWorldMatrix(): Computing kinect world matrix";
		mat = ofMatrix4x4(b.x - a.x, 0, 0, a.x,
			0, b.y - a.y, 0, a.y,
			0, 0, 0, 1,
			0, 0, 0, 1);
	}
	return mat;
}

ofMatrix4x4 KinectGrabber::getWorldMatrix() {
	std::lock_guard<std::mutex> lock(worldMatrixLock);
	return cachedWorldMatrix;
}
