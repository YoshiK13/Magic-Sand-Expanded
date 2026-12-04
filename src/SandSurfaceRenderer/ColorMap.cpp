/***********************************************************************
ColorMap - ColorMap takes care of the colorMaps.
Copyright (c) 2016 Thomas Wolf
--- Adapted from Oliver Kreylos Vrui GLColorMap:
Copyright (c) 1999-2012 Oliver Kreylos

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

#include "ColorMap.h"
#include <filesystem>

bool ColorMap::updateColormap() {
    if (heightMapKeys.size() < 2) {
        return false;
    }
    if (entries.isAllocated())
        entries.clear();
    entries.allocate(numEntries, 1, 3);

    /* Evaluate the color function: */
    for(int i=0;i<numEntries;++i)
    {
        /* Calculate the key value for this color map entry: */
        double val=double(i)*(heightMapKeys.back().height-heightMapKeys.front().height)/double(numEntries-1)+heightMapKeys.front().height;

        /* Find the piecewise linear segment of the color function containing the key value using binary search: */
        int l = 0;
        int r = heightMapKeys.size()-1;
		//if (i == 511)
		//	cout << "pof" << endl;
        while(r-l>1)
        {
            /* Enforce the invariant keys[l]<=val<keys[r]: */
            int m = (l+r)>>1;
            if(heightMapKeys[m].height<=val)
                l=m;
            else
                r=m;
        }
		//if (r == 17)
		//	cout << "paf" << endl;

        /* Evaluate the linear segment: */
        if (r < static_cast<int>(heightMapKeys.size()))
        {
            /* Interpolate linearly: */
            double denom = heightMapKeys[r].height - heightMapKeys[l].height;
            float w = (denom > 0.0) ? float((val - heightMapKeys[l].height) / denom) : 0.0f;
            ofColor tempcol = heightMapKeys[l].color*(1.0f-w)+heightMapKeys[r].color*w;
            entries.setColor(i,0,tempcol);
        }
        else
        {
            /* There is nothing to the right of the last key, so no need to interpolate: */
            entries.setColor(i,0,heightMapKeys.back().color);
        }
    }
    tex.setFromPixels(entries);
    return true;
}

bool ColorMap::scaleRange(float factor)
{
    for (auto& k : heightMapKeys)
        k.height *= factor;
    min *= factor;
    max *= factor;
    return true;
}

bool ColorMap::setColorKey(int key, ofColor color){
    if (key < 0 || key >= static_cast<int>(heightMapKeys.size())) {
        return false;
    }
    heightMapKeys[key].color = color;
    return updateColormap();
}

bool ColorMap::setHeightKey(int key, float height){
    if (key < 0 || key >= static_cast<int>(heightMapKeys.size())) {
        return false;
    }
    heightMapKeys[key].height = height;
    
    std::stable_sort(heightMapKeys.begin(), heightMapKeys.end());
    
    min = heightMapKeys.front().height;
    max = heightMapKeys.back().height;
    return updateColormap();
}

bool ColorMap::addKey(ofColor color, float height){
    heightMapKeys.push_back(HeightMapKey(height,color));
    
    std::stable_sort(heightMapKeys.begin(), heightMapKeys.end());
    
    min = heightMapKeys.front().height;
    max = heightMapKeys.back().height;
    return updateColormap();
}

bool ColorMap::removeKey(int key){
    if (heightMapKeys.size() <= 2 || key < 0 || key >= static_cast<int>(heightMapKeys.size())) {
        return false;
    }
    heightMapKeys.erase(heightMapKeys.begin()+key);
    min = heightMapKeys.front().height;
    max = heightMapKeys.back().height;
    return updateColormap();
}

bool ColorMap::swapKeys(int k1, int k2){
    if (k1 < 0 || k1 >= static_cast<int>(heightMapKeys.size()) ||
        k2 < 0 || k2 >= static_cast<int>(heightMapKeys.size())) {
        return false;
    }
    ofColor tmp = heightMapKeys[k1].color;
    heightMapKeys[k1].color = heightMapKeys[k2].color;
    heightMapKeys[k2].color = tmp;
    return updateColormap();
}

ColorMap::HeightMapKey ColorMap::operator[](int scalar) const
{
    return heightMapKeys[scalar];
}

ofTexture ColorMap::getTexture(void)  // return color map texture
{
    return tex.getTexture();
}

int ColorMap::size() const
{
    return heightMapKeys.size();
}

bool ColorMap::loadFile(string filename) {
    std::vector<HeightMapKey> loadedKeys;
    ofxXmlSettings settings;
    if(settings.loadFile(filename)){
        if (!settings.pushTag("keys")) {
            ofLogError("ColorMap") << "Missing <keys> tag in colormap file: " << filename;
            return false;
        }
        int numberOfSavedPoints = settings.getNumTags("key");
        for(int i = 0; i < numberOfSavedPoints; i++){
            settings.pushTag("key", i);
            
            float h = static_cast<float>(settings.getValue("height", 0.0));
            if (!std::isfinite(h)) {
                settings.popTag();
                continue;
            }
            unsigned char r = static_cast<unsigned char>(ofClamp(settings.getValue("color-r", 0), 0, 255));
            unsigned char g = static_cast<unsigned char>(ofClamp(settings.getValue("color-g", 0), 0, 255));
            unsigned char b = static_cast<unsigned char>(ofClamp(settings.getValue("color-b", 0), 0, 255));
            ofColor c = ofColor(r, g, b);
            loadedKeys.push_back(HeightMapKey(h, c));
            settings.popTag();
        }
        
        settings.popTag(); //pop position
    }
    else{
        ofLogError("ColorMap") << "HeightMapKey file did not load: " << filename;
        return false;
    }

    if (loadedKeys.size() < 2) {
        ofLogError("ColorMap") << "Insufficient keys (<2) in colormap file: " << filename;
        return false;
    }

    heightMapKeys = std::move(loadedKeys);
    std::stable_sort(heightMapKeys.begin(), heightMapKeys.end());
    min = heightMapKeys.front().height;
    max = heightMapKeys.back().height;
    
    return updateColormap();
}

bool ColorMap::saveFile(string filename) {
    std::string resolved = ofToDataPath(filename, true);
    std::string dir = ofFilePath::getEnclosingDirectory(resolved, false);
    if (!dir.empty() && !ofDirectory::doesDirectoryExist(dir, false)) {
        ofDirectory::createDirectory(dir, false, true);
    }
    ofxXmlSettings positions;
    positions.addTag("keys");
    positions.pushTag("keys");
    //points is a vector<ofPoint> that we want to save to a file
    for(int i = 0; i < heightMapKeys.size(); i++){
        //each position tag represents one point
        positions.addTag("key");
        positions.pushTag("key",i);
        //so set the three values in the file
        positions.addValue("height", heightMapKeys[i].height);
        positions.addValue("color-r", heightMapKeys[i].color.r);
        positions.addValue("color-g", heightMapKeys[i].color.g);
        positions.addValue("color-b", heightMapKeys[i].color.b);
        positions.popTag();//pop position
    }
    positions.popTag(); //pop position
    std::filesystem::path targetPath(resolved);
    std::filesystem::path tmpPath = targetPath;
    tmpPath += ".tmp";
    if (!positions.saveFile(tmpPath.string())) {
        std::error_code rmEc;
        std::filesystem::remove(tmpPath, rmEc);
        ofLogError("ColorMap") << "Failed to save colormap to " << resolved;
        return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmpPath, targetPath, ec);
    if (ec) {
        std::error_code rmEc;
        std::filesystem::remove(targetPath, rmEc);
        ec.clear();
        std::filesystem::rename(tmpPath, targetPath, ec);
    }
    if (ec) {
        std::error_code rmEc;
        std::filesystem::remove(tmpPath, rmEc);
        ofLogError("ColorMap") << "Failed to finalize colormap save to " << resolved;
        return false;
    }
    return true;
}

bool ColorMap::createFile(string filename) {
    heightMapKeys.clear();
    
    {
        heightMapKeys.push_back( HeightMapKey(-220.0,ofColor(0, 0,  0)));
        heightMapKeys.push_back( HeightMapKey(-200.0,ofColor(0, 0,  80)));
        heightMapKeys.push_back( HeightMapKey(-170.0,ofColor(0,  30, 100)));
        heightMapKeys.push_back( HeightMapKey(-150.0,ofColor(0,  50, 102)));
        heightMapKeys.push_back( HeightMapKey(-125,ofColor(19, 108, 160)));
        heightMapKeys.push_back( HeightMapKey(-7.5,ofColor(24, 140, 205)));
        heightMapKeys.push_back( HeightMapKey(-2.5,ofColor(135, 206, 250)));
        heightMapKeys.push_back( HeightMapKey(-0.5,ofColor(176, 226, 255)));
        heightMapKeys.push_back( HeightMapKey(0.0,ofColor(0,  97,  71)));
        heightMapKeys.push_back( HeightMapKey(2.5,ofColor(16, 122,  47)));
        heightMapKeys.push_back( HeightMapKey(25,ofColor(232, 215, 125)));
        heightMapKeys.push_back( HeightMapKey(60,ofColor(161,  67,   0)));
        heightMapKeys.push_back( HeightMapKey(90,ofColor(130,  30,  30)));
        heightMapKeys.push_back( HeightMapKey(140,ofColor(161, 161, 161)));
        heightMapKeys.push_back( HeightMapKey(200,ofColor(206, 206, 206)));
        heightMapKeys.push_back( HeightMapKey(220,ofColor(255, 255, 255)));
    }

    ofxXmlSettings positions;
    positions.addTag("keys");
    positions.pushTag("keys");
    //points is a vector<ofPoint> that we want to save to a file
    for(int i = 0; i < heightMapKeys.size(); i++){
        //each position tag represents one point
        positions.addTag("key");
        positions.pushTag("key",i);
        //so set the three values in the file
        positions.addValue("height", heightMapKeys[i].height);
        positions.addValue("color-r", heightMapKeys[i].color.r);
        positions.addValue("color-g", heightMapKeys[i].color.g);
        positions.addValue("color-b", heightMapKeys[i].color.b);
        positions.popTag();//pop position
    }
    positions.popTag(); //pop position
    std::string dir = ofFilePath::getEnclosingDirectory(ofToDataPath(filename, true), false);
    if (!dir.empty() && !ofDirectory::doesDirectoryExist(dir, false)) {
        ofDirectory::createDirectory(dir, false, true);
    }
    if (!positions.saveFile(filename)) {
        ofLogWarning("ColorMap") << "Could not write default colormap file to " << ofToDataPath(filename, true);
    }
    
    min = heightMapKeys.front().height;
    max = heightMapKeys.back().height;
    
    return updateColormap();
}
