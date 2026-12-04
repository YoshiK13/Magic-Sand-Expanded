/***********************************************************************
SandSurfaceRenderer - SandSurfaceRenderer compute and display the colors
on the sand based on the elevation and the colormap.
Copyright (c) 2016 Thomas Wolf

--- Adapted from Oliver Kreylos SurfaceRenderer:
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

You should have received a copy of the GNU General Public License along
with the Magic Sand; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/

#include "SandSurfaceRenderer.h"
#include <algorithm>
#include <cmath>

using namespace ofxCSG;

SandSurfaceRenderer::SandSurfaceRenderer(std::shared_ptr<KinectProjector> const& k, std::shared_ptr<ofAppBaseWindow> const& p)
:settingsLoaded(false),
surfaceDirty(true),
displayGui(false),
active(true),
guiInteractive(true),
editColorMap(false),
gui(nullptr),
gui2(nullptr),
gui3(nullptr),
colorList(nullptr),
selectedColor(0){
    kinectProjector = k;
    projWindow = p;
}

SandSurfaceRenderer::~SandSurfaceRenderer(){
    ofRemoveListener(ofEvents().exit, this, &SandSurfaceRenderer::exit);
    if (saveModal) {
        saveModal->hide();
        saveModal->removeListener();
    }
    if (alertModal) {
        alertModal->hide();
        alertModal->removeListener();
    }
    delete gui;
    delete gui2;
    delete gui3;
    delete colorList;
    gui = nullptr;
    gui2 = nullptr;
    gui3 = nullptr;
    colorList = nullptr;
}

void SandSurfaceRenderer::setup(bool sdisplayGui){
    ofAddListener(ofEvents().exit, this, &SandSurfaceRenderer::exit);
    
    // Sandbox contourlines
    drawContourLines = true; // Flag if topographic contour lines are enabled
	contourLineDistance = 10.0; // Elevation distance between adjacent topographic contour lines in millimiters
    
    // Initialize the fbos and images
    projResX = projWindow ? std::max(1, projWindow->getWidth()) : 800;
    projResY = projWindow ? std::max(1, projWindow->getHeight()) : 600;
    if (ofIsGLProgrammableRenderer()) {
        contourLineFramebufferObject.allocate(projResX+1, projResY+1, GL_R16F);
    }
    if (!contourLineFramebufferObject.isAllocated()) {
        contourLineFramebufferObject.allocate(projResX+1, projResY+1, GL_RGBA16F);
    }
    if (!contourLineFramebufferObject.isAllocated()) {
        contourLineFramebufferObject.allocate(projResX+1, projResY+1, GL_RGBA);
    }
    contourLineFramebufferObject.begin();
    ofClear(0,0,0,255);
    contourLineFramebufferObject.end();

    //Try to load settings file if possible
    if (loadSettings())
    {
        ofLogVerbose("SandSurfaceRenderer") << "SandSurfaceRenderer.setup(): sandSurfaceRendererSettings.xml loaded " ;
        settingsLoaded = true;
    } else {
        ofLogVerbose("SandSurfaceRenderer") << "SandSurfaceRenderer.setup(): sandSurfaceRendererSettings.xml could not be loaded " ;
    }

    // Load colormap folder and set heightmap
    colorMapPath = "colorMaps/";
    ofDirectory dir(colorMapPath);
    dir.allowExt("xml");
    dir.listDir();
    for(int i = 0; i < dir.size(); i++){
        colorMapFilesList.push_back(dir.getName(i));
    }
    std::sort(colorMapFilesList.begin(), colorMapFilesList.end());
    
    bool heighMapFileLoaded = false;
    
    if (settingsLoaded && !colorMapFile.empty())
        heighMapFileLoaded = heightMap.loadFile(colorMapPath+colorMapFile);
    
    if (!heighMapFileLoaded && !colorMapFilesList.empty())
    {
        for (const auto& candidateFile : colorMapFilesList) {
            if (heightMap.loadFile(colorMapPath + candidateFile)) {
                heighMapFileLoaded = true;
                colorMapFile = candidateFile;
                saveSettings();
                settingsLoaded = true;
                break;
            }
        }
    }
    
    if (!heighMapFileLoaded)
    {
        std::string fallbackFile = "HeightColorMap.xml";
        if (ofFile::doesFileExist(colorMapPath + fallbackFile)) {
            fallbackFile = "DefaultHeightColorMap.xml";
        }
        heightMap.createFile(colorMapPath + fallbackFile);
        colorMapFile = fallbackFile;
        if (std::find(colorMapFilesList.begin(), colorMapFilesList.end(), colorMapFile) == colorMapFilesList.end()) {
            colorMapFilesList.push_back(colorMapFile);
            std::sort(colorMapFilesList.begin(), colorMapFilesList.end());
        }
        saveSettings();
        settingsLoaded = true;
    }
    
    // Compute elevation and contour-line transformation ranges from heightMap
    updateColorMapRanges();
    
	kinectROI = kinectProjector->getKinectROI();

    //setup the mesh
    setupMesh();
    
	// Load shaders
    bool loaded = true;
#ifdef TARGET_OPENGLES
    ofLogVerbose("SandSurfaceRenderer") << "setup(): Loading shadersES2";
	loaded = loaded && elevationShader.load("shaders/shadersES2/elevationShader");
	loaded = loaded && heightMapShader.load("shaders/shadersES2/heightMapShader");
#else
	if(ofIsGLProgrammableRenderer()){
        ofLogVerbose("SandSurfaceRenderer") << "setup(): Loading shadersGL3/elevationShader";
		loaded = loaded && elevationShader.load("shaders/shadersGL3/elevationShader");
        ofLogVerbose("SandSurfaceRenderer") << "setup(): Loading shadersGL3/heightMapShader";
		loaded = loaded && heightMapShader.load("shaders/shadersGL3/heightMapShader");
	}else{
        ofLogVerbose("SandSurfaceRenderer") << "setup(): Loading shadersGL2/elevationShader";
		loaded = loaded && elevationShader.load("shaders/shadersGL2/elevationShader");
        ofLogVerbose("SandSurfaceRenderer") << "setup(): Loading shadersGL2/heightMapShader";
		loaded = loaded && heightMapShader.load("shaders/shadersGL2/heightMapShader");
	}
#endif
    if (!loaded)
    {
        ofLogError("GreatSand") << "setup(): shader not loaded" ;
    }
    
    //Prepare fbo
    fboProjWindow.allocate(projResX, projResY, GL_RGBA);
    fboProjWindow.begin();
    ofClear(0,0,0,255);
    fboProjWindow.end();
    
    displayGui = sdisplayGui;
    if (displayGui)
        setupGui();
    
    // Setup range, base plane and conversion matrices
    updateConversionMatrices();
    updateRangesAndBasePlane();
    surfaceDirty = true;
}

void SandSurfaceRenderer::exit(ofEventArgs& e){
    if (saveSettings())
    {
        ofLogVerbose("SandSurfaceRenderer") << "exit(): Settings saved " ;
    } else {
        ofLogVerbose("SandSurfaceRenderer") << "exit(): Settings could not be saved " ;
    }
}

void SandSurfaceRenderer::updateConversionMatrices(){
    // Get conversion matrices
    transposedKinectProjMatrix = kinectProjector->getTransposedKinectProjMatrix();
    transposedKinectWorldMatrix = kinectProjector->getTransposedKinectWorldMatrix();
}

void SandSurfaceRenderer::updateColorMapRanges(){
    // Set elevation Min and Max
    elevationMin = -heightMap.getScalarRangeMin();
    elevationMax = -heightMap.getScalarRangeMax();

    // Calculate the height map elevation scaling and offset coefficients
    float elevRange = elevationMax - elevationMin;
    if (std::abs(elevRange) < 1e-6f) {
        elevRange = -1.0f;
    }
    heightMapScale = (heightMap.getNumEntries()-1)/elevRange;
    heightMapOffset = 0.5f - heightMapScale*elevationMin;

    // Calculate the contourline fbo scaling and offset coefficients
    contourLineDistance = std::max(0.5f, contourLineDistance);
    contourLineFboScale = elevationMin-elevationMax;
    contourLineFboOffset = elevationMax;
    contourLineFactor = contourLineFboScale/contourLineDistance;
}

void SandSurfaceRenderer::updateRangesAndBasePlane(){
    basePlaneEq = kinectProjector->getBasePlaneEq();
    basePlaneNormal = kinectProjector->getBasePlaneNormal();
    basePlaneOffset = kinectProjector->getBasePlaneOffset();

    // Set the FilteredDepthImage native scale - converted to 0..1 when send to the shader
    kinectProjector->updateNativeScale(basePlaneOffset.z+elevationMax, basePlaneOffset.z+elevationMin);
    
    // Calculate the  FilteredDepthImage scaling and offset coefficients
	FilteredDepthScale = elevationMin-elevationMax;
	FilteredDepthOffset = basePlaneOffset.z+elevationMax;
    
    ofLogVerbose("SandSurfaceRenderer") << "setRangesAndBasePlaneEquation(): basePlaneOffset: " << basePlaneOffset ;
    ofLogVerbose("SandSurfaceRenderer") << "setRangesAndBasePlaneEquation(): basePlaneNormal: " << basePlaneNormal ;
}

void SandSurfaceRenderer::setupMesh(){
    // Initialise mesh
    kinectROI = kinectProjector->getKinectROI();
  //  ofVec2f kinectRes = kinectProjector->getKinectRes();
	ofLogVerbose("SandSurfaceRenderer") << "setupMesh. KinectROI: " << kinectROI;

    meshwidth = static_cast<int>(kinectROI.width);
    meshheight = static_cast<int>(kinectROI.height);
    mesh.clear();
    if (meshwidth < 2 || meshheight < 2) {
        surfaceDirty = true;
        return;
    }

	for (int y = 0; y < meshheight; y++)
        for(int x=0;x<meshwidth;x++)
        {
            ofPoint pt = ofPoint(x+kinectROI.x,y+kinectROI.y,0.0f)-ofPoint(0.5,0.5,0); // We move of a half pixel to center the color pixel (more beautiful)
            mesh.addVertex(pt); // make a new vertex
            mesh.addTexCoord(ofVec2f(pt.x, pt.y));
        }
    for(int y=0;y<meshheight-1;y++)
        for(int x=0;x<meshwidth-1;x++)
        {
            mesh.addIndex(x+y*meshwidth);         // 0
            mesh.addIndex((x+1)+y*meshwidth);     // 1
            mesh.addIndex(x+(y+1)*meshwidth);     // 10
            
            mesh.addIndex((x+1)+y*meshwidth);     // 1
            mesh.addIndex((x+1)+(y+1)*meshwidth); // 11
            mesh.addIndex(x+(y+1)*meshwidth);     // 10
        }
    surfaceDirty = true;
}

static bool matricesEqual(const ofMatrix4x4& a, const ofMatrix4x4& b) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (a(r, c) != b(r, c)) {
                return false;
            }
        }
    }
    return true;
}

void SandSurfaceRenderer::update(){
    // Update Renderer state if needed
	if (kinectProjector->getKinectROI() != kinectROI) {
		setupMesh();
        surfaceDirty = true;
    }
    if (kinectProjector->isBasePlaneUpdated() ||
        kinectProjector->getBasePlaneEq() != basePlaneEq ||
        kinectProjector->getBasePlaneOffset() != basePlaneOffset ||
        kinectProjector->getBasePlaneNormal() != basePlaneNormal) {
        updateRangesAndBasePlane();
        surfaceDirty = true;
    }
    if (kinectProjector->isCalibrationUpdated() ||
        !matricesEqual(kinectProjector->getTransposedKinectProjMatrix(), transposedKinectProjMatrix) ||
        !matricesEqual(kinectProjector->getTransposedKinectWorldMatrix(), transposedKinectWorldMatrix)) {
        updateConversionMatrices();
        surfaceDirty = true;
    }
    if (kinectProjector->isNewFrame()) {
        surfaceDirty = true;
    }
    
    // Draw sandbox only when active and depth frame or rendering parameters changed
    if (active && surfaceDirty) {
        if (drawContourLines)
            prepareContourLinesFbo();
        drawSandbox();
        surfaceDirty = false;
    }
    
    // GUI
	if (displayGui && guiInteractive && !ofxModal::visible()) {
		auto* cmDropdown = gui2 ? gui2->getDropdown("Load Color Map") : nullptr;
		const bool dropdownExpanded = (cmDropdown && cmDropdown->getIsExpanded());
		if (gui2) {
			gui2->update();
		}
		if (!dropdownExpanded) {
			if (gui) {
				gui->update();
			}
			if (editColorMap) {
				if (gui3) gui3->update();
				if (colorList) colorList->update();
			}
		}
	}
}

void SandSurfaceRenderer::drawMainWindow(float x, float y, float width, float height){
    ofSetColor(255, 255, 255);
    if (fboProjWindow.isAllocated()) {
        if (kinectProjector && kinectProjector->getIsInverted())
        {
            ofPushMatrix();
            ofTranslate(x + width / 2.0f, y + height / 2.0f);
            ofRotateDeg(180.0f);
            fboProjWindow.draw(-width / 2.0f, -height / 2.0f, width, height);
            ofPopMatrix();
        }
        else
        {
            fboProjWindow.draw(x, y, width, height);
        }
    }
    
    if (displayGui) {
        heightMap.getTexture().draw(gui2->getPosition().x, gui2->getPosition().y+gui2->getHeight(), gui2->getWidth(), 30);
        if (editColorMap){
            gui3->draw();
            colorList->draw();
        }
		gui->draw();
		gui2->draw();
	}
}

void SandSurfaceRenderer::drawProjectorWindow(){
    ofSetColor(255, 255, 255);
	if (fboProjWindow.isAllocated()) {
		fboProjWindow.getTexture().draw(0, 0);
	}
}

void SandSurfaceRenderer::drawSandbox() {
    if (!heightMapShader.isLoaded() || !fboProjWindow.isAllocated()) {
        return;
    }
    fboProjWindow.begin();
    ofClear(0, 0, 0, 255);
    kinectProjector->bind();
    heightMapShader.begin();
    heightMapShader.setUniformTexture("tex0", kinectProjector->getTexture(), 0);
    heightMapShader.setUniformMatrix4f("kinectProjMatrix",transposedKinectProjMatrix);
    heightMapShader.setUniformMatrix4f("kinectWorldMatrix",transposedKinectWorldMatrix);
    heightMapShader.setUniform2f("heightColorMapTransformation",ofVec2f(heightMapScale,heightMapOffset));
    heightMapShader.setUniform2f("depthTransformation",ofVec2f(FilteredDepthScale,FilteredDepthOffset));
    heightMapShader.setUniform4f("basePlaneEq", basePlaneEq);
    heightMapShader.setUniformTexture("heightColorMapSampler",heightMap.getTexture(), 2);
    heightMapShader.setUniformTexture("pixelCornerElevationSampler", contourLineFramebufferObject.getTexture(), 3);
    heightMapShader.setUniform1f("contourLineFactor", contourLineFactor);
    heightMapShader.setUniform1i("drawContourLines", drawContourLines);
    mesh.draw();
    heightMapShader.end();
    kinectProjector->unbind();
    fboProjWindow.end();
}

void SandSurfaceRenderer::prepareContourLinesFbo()
{
    if (!elevationShader.isLoaded() || !contourLineFramebufferObject.isAllocated()) {
        return;
    }
    contourLineFramebufferObject.begin();
    ofClear(255,255,255, 0);
    kinectProjector->bind();
	elevationShader.begin();
    elevationShader.setUniformTexture("tex0", kinectProjector->getTexture(), 0);
    elevationShader.setUniformMatrix4f("kinectProjMatrix",transposedKinectProjMatrix);
    elevationShader.setUniformMatrix4f("kinectWorldMatrix",transposedKinectWorldMatrix);
    elevationShader.setUniform2f("contourLineFboTransformation",ofVec2f(contourLineFboScale,contourLineFboOffset));
    elevationShader.setUniform2f("depthTransformation",ofVec2f(FilteredDepthScale,FilteredDepthOffset));
    elevationShader.setUniform4f("basePlaneEq", basePlaneEq);
    mesh.draw();
    elevationShader.end();
    kinectProjector->unbind();
    contourLineFramebufferObject.end();
}

void SandSurfaceRenderer::setupGui(){
    // instantiate the modal windows //
    auto theme = make_shared<ofxModalThemeProjKinect>();
    saveModal = make_shared<SaveModal>(theme);
    saveModal->addListener(this, &SandSurfaceRenderer::onSaveModalEvent);
    alertModal = make_shared<ofxModalAlert>();
    alertModal->setTheme(theme);
    
    // instantiate the gui //
    gui2 = new ofxDatGui( ofxDatGuiAnchor::TOP_LEFT );
    gui2->addToggle("Contour lines", drawContourLines)->setStripeColor(ofColor::blue);
    gui2->addSlider("Lines distance", 1, 30, contourLineDistance)->setName("Contour lines distance");
    gui2->getSlider("Contour lines distance")->setStripeColor(ofColor::blue);
    gui2->addDropdown("Load Color Map", colorMapFilesList)->setName("Load Color Map");
    gui2->getDropdown("Load Color Map")->setStripeColor(ofColor::yellow);
    gui2->addHeader(":: Display ::", false);

    gui = new ofxDatGui( ofxDatGuiAnchor::NO_ANCHOR );
    gui->setPosition(gui2->getPosition().x, gui2->getPosition().y+gui2->getHeight()+30);
    gui->addButton("Reset colors to color map file")->setName("Reset colors");
    gui->addButton("Save to color map file")->setName("Save");
    gui->addToggle("Edit color map", editColorMap)->setName("Edit");

    gui3 = new ofxDatGui( ofxDatGuiAnchor::NO_ANCHOR );
    gui3->addSlider("Height", -300, 300, 0)->setName("Height");
    gui3->addColorPicker("ColorPicker", ofColor::black);
    gui3->addButton("Undo color change")->setName("Undo");
    gui3->addButton("Move color up")->setName("Move up");
    gui3->addButton("Move color down")->setName("Move down");
    gui3->addButton("Insert new color after current color");
    gui3->addButton("Remove color");
    
    // once the gui has been assembled, register callbacks to listen for component specific events //
    gui2->onToggleEvent(this, &SandSurfaceRenderer::onToggleEvent);
    gui2->onSliderEvent(this, &SandSurfaceRenderer::onSliderEvent);
    gui2->onDropdownEvent(this, &SandSurfaceRenderer::onDropdownEvent);
    gui->onButtonEvent(this, &SandSurfaceRenderer::onButtonEvent);
    gui->onToggleEvent(this, &SandSurfaceRenderer::onToggleEvent);
    gui3->onButtonEvent(this, &SandSurfaceRenderer::onButtonEvent);
    gui3->onSliderEvent(this, &SandSurfaceRenderer::onSliderEvent);
    gui3->onColorPickerEvent(this, &SandSurfaceRenderer::onColorPickerEvent);
    
	gui->setAutoDraw(false);
	gui2->setAutoDraw(false);
	gui3->setAutoDraw(false);
	
	int pos = find(colorMapFilesList.begin(), colorMapFilesList.end(), colorMapFile) - colorMapFilesList.begin();
    if (pos < colorMapFilesList.size())
        gui2->getDropdown("Load Color Map")->select(pos);
    
    // add a scroll view to list colors //
    colorList = new ofxDatGuiScrollView("Colors", 7);
    colorList->setPosition(gui->getPosition().x, gui->getPosition().y+gui->getHeight());
    colorList->onScrollViewEvent(this, &SandSurfaceRenderer::onScrollViewEvent);
    populateColorList();
    gui3->setPosition(colorList->getX(), colorList->getY()+colorList->getHeight());
}

void SandSurfaceRenderer::updateColorListColor(int i, int j){
    ofColor kc = heightMap[j].color;
    ofColor kb = kc;
    float st = (kc.getSaturation() > 10) ? kc.getSaturation()-10 : 0;
    float bt = (kc.getBrightness() < 245) ? kc.getBrightness()+10 : 255;
    kb.setSaturation(st);
    kb.setBrightness(bt);
    colorList->get(i)->setBackgroundColors(kc, kb, kb);
    colorList->get(i)->setLabelColor(kc.getInverted());
}

void SandSurfaceRenderer::populateColorList(){
    colorList->clear();
    if (heightMap.size() < 2) {
        return;
    }
    for (int i = 0 ; i < heightMap.size() ; i++){
        int j = heightMap.size()-1-i;
        colorList->add("color");
        updateColorListColor(i, j);
        colorList->get(i)->setLabel("Height: "+ofToString(heightMap[j].height));
    }
    //Initiate color controls
    selectColorListItem(0, false);
}

void SandSurfaceRenderer::onButtonEvent(ofxDatGuiButtonEvent e){
    if (e.target->is("Save")) {
        saveModal->show();
    } else if (e.target->is("Reset colors")) {
        if (heightMap.loadFile(colorMapPath+colorMapFile)) {
            populateColorList();
            updateColorMapRanges();
            updateRangesAndBasePlane();
        }
    } else if (e.target->is("Insert new color after current color")){
        const int prevCount = heightMap.size();
        const int j = prevCount - 1 - selectedColor;
        if (j < 0 || j >= prevCount) {
            return;
        }
        const float newheight = (j > 0) ? (heightMap[j - 1].height + heightMap[j].height) * 0.5f : heightMap[j].height - 1.0f;
        const ofColor newColor = heightMap[j].color;
        const int targetSelection = selectedColor + 1;
        heightMap.addKey(newColor, newheight);
        updateColorMapRanges();
        updateRangesAndBasePlane();
        populateColorList();
        const int clampedSel = std::clamp(targetSelection, 0, std::max(0, heightMap.size() - 1));
        selectColorListItem(clampedSel, true);
    } else if (e.target->is("Remove color")){
        if (heightMap.size() > 2){
            int j = heightMap.size()-1-selectedColor;
            if (j >= 0 && j < heightMap.size()) {
                heightMap.removeKey(j);
                updateColorMapRanges();
                updateRangesAndBasePlane();
                colorList->remove(selectedColor);
                int newIdx = std::min(selectedColor, std::max(0, heightMap.size() - 1));
                selectColorListItem(newIdx, false);
            }
        }
    } else if (e.target->is("Move up")){
        int i = selectedColor;
        int j = heightMap.size()-1-i;
        if (i > 0 && j >= 0 && j + 1 < heightMap.size()){
            heightMap.swapKeys(j, j+1);
            updateColorListColor(i, j);
            updateColorListColor(i-1, j+1);
            selectColorListItem(i - 1, true);
       }
    } else if (e.target->is("Move down")){
        int i = selectedColor;
        int j = heightMap.size()-1-i;
        if (j > 0 && j < heightMap.size()){
            heightMap.swapKeys(j, j-1);
            updateColorListColor(i, j);
            updateColorListColor(i+1, j-1);
            selectColorListItem(i + 1, true);
        }
    } else if (e.target->is("Undo")){
        int i = selectedColor;
        int j = heightMap.size()-1-i;
        if (j >= 0 && j < heightMap.size()) {
            heightMap.setColorKey(j, undoColor);
            gui3->getColorPicker("ColorPicker")->setColor(undoColor);
            updateColorListColor(i, j);
        }
    }
    surfaceDirty = true;
}

void SandSurfaceRenderer::onToggleEvent(ofxDatGuiToggleEvent e){
    if (e.target->is("Contour lines")) {
        drawContourLines = e.checked;
        surfaceDirty = true;
    } else if (e.target->is("Edit")) {
        editColorMap = e.checked;
    }
}

void SandSurfaceRenderer::onColorPickerEvent(ofxDatGuiColorPickerEvent e){
    if (e.target->is("ColorPicker")) {
        int i = selectedColor;
        int j = heightMap.size()-1-i;
        if (j >= 0 && j < heightMap.size()) {
            heightMap.setColorKey(j, e.color);
            updateColorListColor(i, j);
            surfaceDirty = true;
        }
    }
}

void SandSurfaceRenderer::onSliderEvent(ofxDatGuiSliderEvent e){
    if (e.target->is("Contour lines distance")) {
        contourLineDistance = std::max(0.5f, static_cast<float>(e.value));
        contourLineFactor = contourLineFboScale/contourLineDistance;        
        surfaceDirty = true;
    } else if (e.target->is("Height")) {
        int i = selectedColor;
        int j = heightMap.size()-1-i;
        if (j >= 0 && j < heightMap.size()) {
            heightMap.setHeightKey(j, e.value);
            updateColorMapRanges();
            updateRangesAndBasePlane();
            if (i >= 0 && i < colorList->getNumItems() && colorList->get(i)) {
                colorList->get(i)->setLabel("Height: "+ofToString(e.value));
            }
            surfaceDirty = true;
        }
    }
}

void SandSurfaceRenderer::onDropdownEvent(ofxDatGuiDropdownEvent e){
    if (heightMap.loadFile(colorMapPath+e.target->getLabel())) {
        colorMapFile = e.target->getLabel();
        populateColorList();
        updateColorMapRanges();
        updateRangesAndBasePlane();
        saveSettings();
        surfaceDirty = true;
    }
}

void SandSurfaceRenderer::selectColorListItem(int index, bool clearPrevious){
    const int count = heightMap.size();
    if (count < 1 || !colorList || index < 0 || index >= count) {
        return;
    }
    if (clearPrevious && selectedColor >= 0 && selectedColor < count && selectedColor != index) {
        if (auto* prevItem = colorList->get(selectedColor)) {
            prevItem->setLabelAlignment(ofxDatGuiAlignment::LEFT);
        }
    }
    if (auto* curItem = colorList->get(index)) {
        curItem->setLabelAlignment(ofxDatGuiAlignment::CENTER);
    }
    int j = count - 1 - index;
    gui3->getColorPicker("ColorPicker")->setColor(heightMap[j].color);
    undoColor = heightMap[j].color;
    ofxDatGuiSlider* hgt = gui3->getSlider("Height");
    hgt->setMin(heightMap.getScalarRangeMin());
    hgt->setMax(heightMap.getScalarRangeMax());
    float nmax = (j < count - 1) ? heightMap[j + 1].height : heightMap[j].height + 100.0f;
    hgt->setMax(nmax);
    float nmin = (j > 0) ? heightMap[j - 1].height : heightMap[j].height - 100.0f;
    hgt->setMin(nmin);
    hgt->setValue(heightMap[j].height);
    selectedColor = index;
}

void SandSurfaceRenderer::onScrollViewEvent(ofxDatGuiScrollViewEvent e){
    if (e.index != selectedColor){
        selectColorListItem(e.index, true);
    }
}

void SandSurfaceRenderer::onSaveModalEvent(ofxModalEvent e){
    if (e.type == ofxModalEvent::SHOWN){
        cout << "save modal window is open" << endl;
    }   else if (e.type == ofxModalEvent::HIDDEN){
        cout << "save modal window is closed" << endl;
    }   else if (e.type == ofxModalEvent::CANCEL){
        ofLogVerbose("SandSurfaceRenderer") << "save cancel button pressed: Aborting" ;
    }   else if (e.type == ofxModalEvent::CONFIRM){
        string filen = saveModal->getTextInput();
        const std::size_t first = filen.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) {
            ofLogWarning("SandSurfaceRenderer") << "onSaveModalEvent(): empty colormap filename ignored";
            if (alertModal) {
                alertModal->setTitle("Save Color Map");
                alertModal->alert("Please enter a non-empty filename for the color map.");
            }
            return;
        }
        const std::size_t last = filen.find_last_not_of(" \t\r\n");
        filen = ofFilePath::getFileName(filen.substr(first, last - first + 1));
        if (filen.empty() || filen[0] == '.') {
            ofLogWarning("SandSurfaceRenderer") << "onSaveModalEvent(): invalid colormap filename ignored";
            if (alertModal) {
                alertModal->setTitle("Save Color Map");
                alertModal->alert("Invalid colormap filename. Avoid leading dots or empty names.");
            }
            return;
        }
        if (filen.size() < 4 || ofToLower(filen.substr(filen.size() - 4)) != ".xml") {
            filen += ".xml";
        }
        if (heightMap.saveFile(colorMapPath + filen)) {
            colorMapFile = filen;
            if (std::find(colorMapFilesList.begin(), colorMapFilesList.end(), filen) == colorMapFilesList.end()) {
                colorMapFilesList.push_back(filen);
                std::sort(colorMapFilesList.begin(), colorMapFilesList.end());
                gui2->getDropdown("Load Color Map")->setOptions(colorMapFilesList);
            }
            auto it = std::find(colorMapFilesList.begin(), colorMapFilesList.end(), colorMapFile);
            if (it != colorMapFilesList.end()) {
                gui2->getDropdown("Load Color Map")->select(static_cast<int>(it - colorMapFilesList.begin()));
            }
            saveSettings();
            ofLogVerbose("SandSurfaceRenderer") << "save confirm button pressed, filename: " << filen;
        } else {
            ofLogError("SandSurfaceRenderer") << "Failed to save colormap file: " << colorMapPath + filen;
            if (alertModal) {
                alertModal->setTitle("Save Color Map Failed");
                alertModal->alert("Could not save color map file '" + filen + "'. Check disk permissions.");
            }
        }
    }
}


//TODO: Save additionnal settings

bool SandSurfaceRenderer::loadSettings(){
    string settingsFile = "settings/sandSurfaceRendererSettings.xml";
    
    ofXml xml;
    if (!xml.load(settingsFile))
        return false;
    auto root = xml.getChild("SURFACERENDERERSETTINGS");
    if (!root)
        return false;
    auto cmNode = root.getChild("colorMapFile");
    if (cmNode && !cmNode.getValue().empty()) {
        colorMapFile = ofFilePath::getFileName(cmNode.getValue());
    }
    auto contourNode = root.getChild("drawContourLines");
    if (contourNode) {
        drawContourLines = contourNode.getBoolValue();
    }
    auto distNode = root.getChild("contourLineDistance");
    if (distNode) {
        contourLineDistance = distNode.getFloatValue();
    }
    if (!std::isfinite(contourLineDistance) || contourLineDistance < 0.5f) {
        contourLineDistance = 10.0f;
    }
    
    return !colorMapFile.empty();
}

bool SandSurfaceRenderer::saveSettings(){
    string settingsFile = "settings/sandSurfaceRendererSettings.xml";
    ensureParentDirectory(settingsFile, true);

    ofXml xml;
    auto root = xml.appendChild("SURFACERENDERERSETTINGS");
    root.appendChild("colorMapFile").set(colorMapFile);
    root.appendChild("drawContourLines").set(drawContourLines);
    root.appendChild("contourLineDistance").set(formatFloat(contourLineDistance));
    bool ok = saveXmlAtomic(xml, settingsFile, true);
    if (!ok) {
        ofLogError("SandSurfaceRenderer") << "Failed to save settings to " << ofToDataPath(settingsFile, true);
    }
    return ok;
}


