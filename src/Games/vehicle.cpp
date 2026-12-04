/***********************************************************************
vehicle.cpp - vehicle class (animals/BOIDS moving in the sandbox)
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

#include "vehicle.h"
#include <algorithm>
#include <cmath>

// Default value of static variable
bool Vehicle::DrawFlipped = false;

Vehicle::Vehicle(std::shared_ptr<KinectProjector> const& k, ofPoint slocation, ofRectangle sborders, bool sliveInWater, ofVec2f smotherLocation) {
    kinectProjector = k;
    liveInWater = sliveInWater;
    location = slocation;
    borders = sborders;
    globalVelocityChange.set(0, 0);
    velocity.set(0.0, 0.0);
    angle = 0;
    size = 1.0f;
    beach = false;
    border = false;
    beachDist = 1.0f;
    maxVelocityChange = 0.5f;
    maxRotation = 30.0f;
    minborderDist = 50;
    desiredseparation = 10;
    wanderR = 10.0f;
    wanderD = 80.0f;
    change = 0.3f;
    wandertheta = 0;
    topSpeed = 1.0f;
    maxAge = 120;
    DeathAge = 120;
    mother = false;
    motherLocation = smotherLocation;
	spawnTime = GetTimeStamp();
	isFleeing = false;
	tailPhase = 0.0f;
}

void Vehicle::updateBeachDetection(){
    if (!kinectProjector) return;
    // Find sandbox gradients and elevations in the next 10 steps of vehicle v, update vehicle variables
    ofPoint futureLocation;
    futureLocation = location;
    beachSlope = ofVec2f(0);
    beach = false;
    int i = 1;
    while (i < 10 && !beach)
    {
        const float elev = kinectProjector->elevationAtKinectCoord(futureLocation.x, futureLocation.y);
        if (elev <= -900.0f) {
            break;
        }
        const bool onLand = (elev >= 0.0f);
        if ((onLand && liveInWater) || (!onLand && !liveInWater))
        {
            beach = true;
            beachDist = i;
            beachSlope = kinectProjector->gradientAtKinectCoord(futureLocation.x,futureLocation.y);
            if (liveInWater)
                beachSlope *= -1;
        }
        futureLocation += velocity; // Go to next future location step
        i++;
    }
}

void Vehicle::setBorders(const ofRectangle& sborders)
{
    borders = sborders;
    internalBorders = borders;
    if (borders.width > minborderDist && borders.height > minborderDist)
        internalBorders.scaleFromCenter((borders.width - minborderDist) / borders.width, (borders.height - minborderDist) / borders.height);
}

ofPoint Vehicle::bordersEffect(){
    ofPoint desired, futureLocation;
    
    // Predict location 10 (arbitrary choice) frames ahead
    futureLocation = location + velocity*10;
    
    ofPoint target = location;
    if (!internalBorders.inside(futureLocation)){ // Go to the opposite direction
        border = true;
        if (futureLocation.x <= internalBorders.getLeft())
            target.x = borders.getRight();
        if (futureLocation.y <= internalBorders.getTop())
            target.y = borders.getBottom();
        if (futureLocation.x >= internalBorders.getRight())
            target.x = borders.getLeft();
        if (futureLocation.y >= internalBorders.getBottom())
            target.y = borders.getTop();
    } else {
        border = false;
    }
    
    desired = target - location;
    desired.normalize();
    desired *= topSpeed;
    
    ofPoint velocityChange(0);
    velocityChange = desired - velocity;
    velocityChange.limit(maxVelocityChange);
    return velocityChange;
}

ofPoint Vehicle::wanderEffect(){
    
    ofPoint velocityChange, desired;
    
    wandertheta += ofRandom(-change,change);     // Randomly change wander theta
    
    ofPoint front = velocity;
    front.normalize();
    front *= wanderD;
    ofPoint circleloc = location + front;
    
	float h = std::atan2(front.y, front.x); // Heading in radians to offset wandertheta
    
    ofPoint circleOffSet = ofPoint(wanderR*cos(wandertheta+h),wanderR*sin(wandertheta+h));
    ofPoint target = circleloc + circleOffSet;
    
    desired = target - location;
    desired.normalize();
    desired *= topSpeed;
    
    velocityChange = desired - velocity;
    velocityChange.limit(maxVelocityChange);
    
    return velocityChange;
}

ofPoint Vehicle::slopesEffect(){
    ofPoint desired, velocityChange;
    
    desired = beachSlope;
    desired.normalize();
    desired *= topSpeed;
    if(beach && beachDist > 0.0001f){
        desired /= beachDist; // The closest the beach is, the more we want to avoid it
    }
    velocityChange = desired - velocity;
    velocityChange.limit(maxVelocityChange);
    
    return velocityChange;
}

ofPoint Vehicle::seekMotherEffect(){
    ofPoint desired;
    desired = motherLocation - location;
    
    float d = desired.length();
    desired.normalize();
    
    //If we are closer than 10 pixels slow down smoothly
    if (d < 10) {
        desired *= ofMap(d, 0, 10, 0, topSpeed, true);
        mother = true;
    } else {
        mother = false;
        //Otherwise, proceed at maximum speed.
        desired *= topSpeed;
    }
    
    ofPoint velocityChange;
    velocityChange = desired - velocity;
    velocityChange.limit(maxVelocityChange);
    
    //If we are further than XX pixels we don't see the mother
    if (d > 100) {
        velocityChange = ofPoint(0);
    }
    
    return velocityChange;
}


ofPoint Vehicle::arrivalEffect(ofPoint target)
{
	ofPoint desired;
	desired = target - location;

	float d = desired.length();
	desired.normalize();

	//If we are closer than 10 pixels slow down smoothly
	if (d < 10) {
		desired *= ofMap(d, 0, 10, 0, topSpeed, true);
	}
	else {
		//Otherwise, proceed at maximum speed.
		desired *= topSpeed;
	}

	ofPoint velocityChange;
	velocityChange = desired - velocity;
	velocityChange.limit(maxVelocityChange);

	return velocityChange;
}

std::vector<ofVec2f> Vehicle::getForces(void)
{
    std::vector<ofVec2f> Forces;
    Forces.push_back( separateF);
	Forces.push_back(alignF);
	Forces.push_back(cohesionF);
    Forces.push_back( seekF);
    Forces.push_back( bordersF);
    Forces.push_back( slopesF);
    Forces.push_back( wanderF);
    return Forces;
}

void Vehicle::setSizeAndSpeed(double sz)
{
	size = sz;
}

void Vehicle::applyVelocityChange(const ofPoint & velocityChange){
    globalVelocityChange += velocityChange;
}

int Vehicle::GetTimeStamp()
{
	return static_cast<int>(ofGetElapsedTimef());
}

void Vehicle::update(){
    if (!kinectProjector) return;
    projectorCoord = kinectProjector->kinectCoordToProjCoord(location.x, location.y);
    const float dt = std::clamp(static_cast<float>(ofGetLastFrameTime()), 0.0f, 0.1f);
    const float speedRatio = (topSpeed > 1e-6f) ? (velocity.length() / topSpeed) : 0.0f;
    const float fact = 50.0f + 250.0f * speedRatio;
    tailPhase = std::fmod(tailPhase + dt * fact, 100.0f);

    if (!mother || velocity.lengthSquared() != 0)
    {
        const float dtScale = std::clamp(dt * 60.0f, 0.1f, 3.0f);
        velocity += globalVelocityChange * dtScale;
        velocity.limit(topSpeed);
        location += velocity * dtScale;
        if (borders.width > 0.0f && borders.height > 0.0f) {
            location.x = ofClamp(location.x, borders.getLeft(), borders.getRight());
            location.y = ofClamp(location.y, borders.getTop(), borders.getBottom());
        }
        globalVelocityChange *= 0;
        
        if (velocity.lengthSquared() > 1e-6f) {
            float desiredAngle = ofRadToDeg(atan2(velocity.y, velocity.x));
            float angleChange = desiredAngle - angle;
            angleChange += (angleChange > 180) ? -360 : (angleChange < -180) ? 360 : 0;
            angleChange *= velocity.length();
            if (topSpeed > 1e-6f)
                angleChange /= topSpeed;
            angleChange = std::max(std::min(angleChange, maxRotation), -maxRotation);
            angle += angleChange;
            if (angle > 180.0f) {
                angle = std::fmod(angle + 180.0f, 360.0f) - 180.0f;
            } else if (angle < -180.0f) {
                angle = std::fmod(angle - 180.0f, 360.0f) + 180.0f;
            }
        }
    }
    else
    {
        globalVelocityChange *= 0;
    }
}


//==============================================================
// Derived class Fish
//==============================================================

void Fish::setup(){
    minborderDist = 50;
    internalBorders = borders;
    if (borders.width > minborderDist && borders.height > minborderDist)
        internalBorders.scaleFromCenter((borders.width-minborderDist)/borders.width, (borders.height-minborderDist)/borders.height);
    
    wanderR = 10;         // Radius for our "wander circle"
    wanderD = 80;         // Distance for our "wander circle"
    change = 0.3;
    
//    r = 12;
    desiredseparation = 10;
   // maxVelocityChange = 1;
    maxRotation = 30;
	isOldest = false;
	maxAge = 120; // Max two minutes lifetime
	
	// Start fish within [0, DeathAge/2] so Frame 1 doesn't trigger a mass die-off
	DeathAge = maxAge / 4 + ofRandom(3 * maxAge / 4);
	spawnTime = GetTimeStamp() - ofRandom(DeathAge * 0.5f);
	UpdateAgeAndSize();
}

void Fish::UpdateAgeAndSize()
{
	int currentAge = getCurrentAge();
	float minSize = 1;
	float maxSize = 6;
	double sz = ofMap(currentAge, 0, maxAge, minSize, maxSize, true);
	setSizeAndSpeed(sz);
}

int Fish::getCurrentAge()
{
	return GetTimeStamp() - spawnTime;
}

void Fish::reSpawn(vector<Fish>& vehicles)
{
	if (vehicles.empty())
		return;

	// Do not find your self as the oldest
	spawnTime = GetTimeStamp();

	// Find oldest fish
	int idx = -1;
	int oldestAge = -1;
	for (int i = 0; i < static_cast<int>(vehicles.size()); i++)
	{
		vehicles[i].isOldest = false;
		if (vehicles[i].getCurrentAge() > oldestAge)
		{
			idx = i;
			oldestAge = vehicles[i].getCurrentAge();
		}
	}
	if (idx < 0)
		idx = 0;
	vehicles[idx].isOldest = true;

	// Spawn right in mother
	location = vehicles[idx].getLocation();

	// Go back in time to create fish that are big at start
	spawnTime = GetTimeStamp() - ofRandom(maxAge / 10);
	DeathAge =  maxAge / 4 + ofRandom(3 * maxAge/4);
	UpdateAgeAndSize();
}

ofPoint Fish::wanderEffect(){
    
    ofPoint velocityChange, desired;
    
    wandertheta += ofRandom(-change,change);     // Randomly change wander theta
    
    ofPoint front = velocity;
    front.normalize();
    front *= wanderD;
    ofPoint circleloc = location + front;
    
    float h = std::atan2(front.y, front.x); // Heading in radians
    
    ofPoint circleOffSet = ofPoint(wanderR*cos(wandertheta+h),wanderR*sin(wandertheta+h));
    ofPoint target = circleloc + circleOffSet;
    
    desired = target - location;
    desired.normalize();
    desired *= topSpeed;
    
    velocityChange = desired - velocity;
    velocityChange.limit(maxVelocityChange);
    
    return velocityChange;
}


ofPoint Fish::fleeEffect(std::vector<DangerousBOID>& dangers)
{
	ofPoint SumVelocityChange;
	isFleeing = false;
	for (int i = 0; i < dangers.size(); i++)
	{
		ofPoint target = dangers[i].location;

		ofPoint desired;
		desired = location - target;

		float d = desired.length();

		if (d < dangers[i].size)
		{
			desired.normalize();

			desired *= topSpeed;

			ofPoint velocityChange = desired - velocity;

			SumVelocityChange += velocityChange;
			isFleeing = true;
		}
	}
	SumVelocityChange.limit(maxVelocityChange);
	return SumVelocityChange;
}


void Fish::computeFlockingForces(std::vector<Fish>& vehicles)
{
	const float neighbordist = 10.0f + size;
	const float neighbordistSq = neighbordist * neighbordist;

	ofPoint sepSum;
	ofPoint alignSum;
	ofPoint cohSum;
	int sepCount = 0;
	int neighborCount = 0;

	for (const auto& other : vehicles)
	{
		const ofPoint& otherLoc = other.getLocation();
		const ofPoint diff = location - otherLoc;
		const float dSq = diff.lengthSquared();
		if (dSq <= 1e-6f)
			continue;

		const float sepDist = (size + other.size) * 1.5f;
		if (dSq < sepDist * sepDist)
		{
			sepSum += diff / dSq;
			sepCount++;
		}
		if (dSq < neighbordistSq)
		{
			alignSum += other.velocity;
			cohSum += otherLoc;
			neighborCount++;
		}
	}

	separateF = ofVec2f(0);
	if (sepCount > 0)
	{
		sepSum /= sepCount;
		sepSum.normalize();
		sepSum *= topSpeed;
		sepSum -= velocity;
		sepSum.limit(maxVelocityChange);
		separateF = sepSum;
	}

	alignF = ofVec2f(0);
	cohesionF = ofVec2f(0);
	if (neighborCount > 0)
	{
		alignSum /= neighborCount;
		alignSum.normalize();
		alignSum *= topSpeed;
		alignSum -= velocity;
		alignSum.limit(maxVelocityChange);
		alignF = 0.5f * alignSum;

		cohSum /= neighborCount;
		ofPoint cohDesired = cohSum - location;
		cohDesired.normalize();
		cohDesired *= topSpeed;
		cohDesired -= velocity;
		cohDesired.limit(maxVelocityChange);
		cohesionF = 0.2f * cohDesired;
	}
}


void Fish::applyBehaviours(bool seekMother, std::vector<Fish>& vehicles, std::vector<DangerousBOID>& dangers){
	int currentAge = getCurrentAge();
	if (currentAge > DeathAge)
	{
		reSpawn(vehicles);
	}
	UpdateAgeAndSize();
	updateBeachDetection();

	computeFlockingForces(vehicles);
    seekF = ofVec2f(0);
    if (seekMother)
        seekF = seekMotherEffect();
    bordersF = bordersEffect();
    slopesF = slopesEffect();
    wanderF = wanderEffect();

	if (dangers.size() > 0)
	{
		fleeF = fleeEffect(dangers);
	}
	else
	{
		fleeF = ofVec2f(0);
		isFleeing = false;
	}
    
    //    separateF*=1;//2;
    seekF *= 1;
    bordersF *=2;
    slopesF *= 2;//2;
    wanderF *= 0.8;
    
    if (beach){
        applyVelocityChange(slopesF);
    }
    if (border){
        applyVelocityChange(bordersF);
    }
    applyVelocityChange(separateF);
	applyVelocityChange(alignF);
	applyVelocityChange(cohesionF);
	applyVelocityChange(fleeF);

    if (seekF.lengthSquared() == 0){
        applyVelocityChange(wanderF);
    } else {
        applyVelocityChange(seekF);
    }
  
}



void Fish::draw()
{
    ofPushStyle();
    ofPushMatrix();
    ofTranslate(projectorCoord);
	if (DrawFlipped)
		ofRotateDeg(180+angle);
	else
		ofRotateDeg(angle);

    // Compute tail angle safely using smoothly integrated phase
    float nv = 0.5f;
    float tailangle = nv / 25.0f * (std::abs(tailPhase - 50.0f) - 25.0f);
    
    // Color of the fish
    float hsb = (255.0f / 50.0f) * std::abs(std::fmod(ofGetElapsedTimef() * 50.0f, 100.0f) - 50.0f);
    
    // Fish scale
    float sc = size;
    float tailSize = 1*sc;
    float fishLength = 2*sc;
    float fishHead = tailSize;
    
    ofPolyline fish;
    fish.curveTo( ofPoint(-fishLength-tailSize*cos(tailangle+0.8), tailSize*sin(tailangle+0.8)));
    fish.curveTo( ofPoint(-fishLength-tailSize*cos(tailangle+0.8), tailSize*sin(tailangle+0.8)));
    fish.curveTo( ofPoint(-fishLength, 0));
    fish.curveTo( ofPoint(0, -fishHead));
    fish.curveTo( ofPoint(fishHead, 0));
    fish.curveTo( ofPoint(0, fishHead));
    fish.curveTo( ofPoint(-fishLength, 0));
    fish.curveTo( ofPoint(-fishLength-tailSize*cos(tailangle-0.8), tailSize*sin(tailangle-0.8)));
    fish.curveTo( ofPoint(-fishLength-tailSize*cos(tailangle-0.8), tailSize*sin(tailangle-0.8)));
    fish.close();
    ofSetLineWidth(ofIsGLProgrammableRenderer() ? 1.0f : 2.0f);
    ofColor c = ofColor(180,180,180);
    if (mother)
    {
        c.setHsb(static_cast<int>(hsb), 255, 255); // rainbow
        ofSetColor(c);
        ofFill();
        ofBeginShape();
        for (const auto& pt : fish.getVertices()) {
            ofVertex(pt.x, pt.y);
        }
        ofEndShape(true);
    } else {
        ofSetColor(c);
        ofNoFill();
    }
    fish.draw();
    if (mother)
    {
        c.setHsb(255 - static_cast<int>(hsb), 255, 255); // rainbow
        ofSetColor(c);
    }
	if (DeathAge - getCurrentAge() < 10)
	{
		// soon dying
		c = ofColor(128, 128, 128);
		ofSetColor(c);
		ofFill();
	}
	if (isOldest)
	{
		c = ofColor(255, 192, 203);
		ofSetColor(c);
		ofFill();
	}
	if (isFleeing)
	{
		c = ofColor(255, 0, 0);
		ofSetColor(c);
		ofFill();
	}

	ofDrawCircle(0, 0, sc*0.5);
    ofPopMatrix();
    ofPopStyle();
}

void Fish::setSizeAndSpeed(double sz)
{
	size = sz;
	topSpeed = size / 4;
	maxVelocityChange = size / 8;

	if (isFleeing)
	{
		topSpeed *= 1.5;
		maxVelocityChange *= 1.5;
	}
}

//==============================================================
// Derived class Rabbit
//==============================================================

void Rabbit::setup(){
    minborderDist = 50;
    internalBorders = borders;
    if (borders.width > minborderDist && borders.height > minborderDist)
        internalBorders.scaleFromCenter((borders.width-minborderDist)/borders.width, (borders.height-minborderDist)/borders.height);
    
    wanderR = 50;         // Radius for our "wander circle"
    wanderD = 0;         // Distance for our "wander circle"
    change = 1;
    
//    r = 12;
    desiredseparation = 24;
    maxVelocityChange = 1;
    maxRotation = 360;
    topSpeed = 1;
    velocityIncreaseStep = 0.25f;
    maxStraightPath = 20;
    currentStraightPathLength = 0;
    minVelocity = 0.3f;
    
    minWaitingTime = 2;
    maxWaitingTime = 10;
    waitCounter = 0;
    waitTime = 0;
    setWait = false;

    const float sc = 1.0f;
    ofPath bodyPath;
    bodyPath.curveTo(ofPoint(-2 * sc, 5.5f * sc));
    bodyPath.curveTo(ofPoint(-2 * sc, 5.5f * sc));
    bodyPath.curveTo(ofPoint(-9 * sc, 7.5f * sc));
    bodyPath.curveTo(ofPoint(-17 * sc, 0.0f));
    bodyPath.curveTo(ofPoint(-9 * sc, -7.5f * sc));
    bodyPath.curveTo(ofPoint(-2 * sc, -5.5f * sc));
    bodyPath.curveTo(ofPoint(4 * sc, 0.0f));
    bodyPath.curveTo(ofPoint(4 * sc, 0.0f));
    bodyPath.close();
    bodyMesh = bodyPath.getTessellation();

    ofPath headPath;
    headPath.curveTo(ofPoint(0.0f, 1.5f * sc));
    headPath.curveTo(ofPoint(0.0f, 1.5f * sc));
    headPath.curveTo(ofPoint(-3 * sc, 1.5f * sc));
    headPath.curveTo(ofPoint(-9 * sc, 3.5f * sc));
    headPath.curveTo(ofPoint(0.0f, 5.5f * sc));
    headPath.curveTo(ofPoint(8 * sc, 0.0f));
    headPath.curveTo(ofPoint(0.0f, -5.5f * sc));
    headPath.curveTo(ofPoint(-9 * sc, -3.5f * sc));
    headPath.curveTo(ofPoint(-3 * sc, -1.5f * sc));
    headPath.curveTo(ofPoint(0.0f, -1.5f * sc));
    headPath.curveTo(ofPoint(0.0f, -1.5f * sc));
    headPath.close();
    headMesh = headPath.getTessellation();
}

ofPoint Rabbit::wanderEffect(){
    
    ofPoint velocityChange, desired;
    
    wandertheta = ofRandom(-change,change);     // Randomly change wander theta
    
    float currDir = ofDegToRad(angle);
    ofPoint front = ofVec2f(cos(currDir), sin(currDir));
    
    front.normalize();
    front *= wanderD;
    ofPoint circleloc = location + front;
    
    //    float h = ofRadToDeg(atan2(front.x,front.y));
    //	float h = std::atan2(front.y, front.x); // Heading in radians to offset wandertheta
    
    ofPoint circleOffSet = ofPoint(wanderR*cos(wandertheta+currDir),wanderR*sin(wandertheta+currDir));
    ofPoint target = circleloc + circleOffSet;
    
    desired = target - location;
    desired.normalize();
    desired *= topSpeed;
    
    velocityChange = desired;// - velocity;
    velocityChange.limit(maxVelocityChange);
    
    return velocityChange;
}

void Rabbit::applyBehaviours(bool seekMother, std::vector<Rabbit>& vehicles){
    updateBeachDetection();
    
    seekF = ofVec2f(0);
    if (seekMother)
        seekF = seekMotherEffect();
    bordersF = bordersEffect();
    slopesF = slopesEffect();
    
    seekF *= 1;
    bordersF *= 0.5;
    slopesF *= 2;
    
    float currDir = ofDegToRad(angle);
    ofPoint oldDir = ofVec2f(cos(currDir), sin(currDir));
    oldDir.scale(velocityIncreaseStep);
    if (beach && beachDist > 0.0001f)
        oldDir.scale(velocityIncreaseStep/beachDist);
    
    if (setWait){
        waitCounter++;
        if (waitCounter > waitTime){
            setWait = false;
            wanderF = wanderEffect();
            ofPoint newDir;
            if (seekF.lengthSquared() == 0){
                newDir = wanderF;
            } else {
                newDir = seekF;
            }

            if (border)
                newDir += bordersF;
            if (beach)
                newDir += slopesF;
            
            newDir.scale(velocityIncreaseStep);
            applyVelocityChange(newDir);
            
            currentStraightPathLength = 0;
            angle = ofRadToDeg(atan2(newDir.y,newDir.x));
            
        }
    } else {
        if (!beach && !border && !mother && currentStraightPathLength < maxStraightPath)
        {
            
            applyVelocityChange(oldDir); // Just accelerate
            currentStraightPathLength++;
        } else { // We need to decelerate and then change direction
            if (velocity.lengthSquared() > minVelocity*minVelocity) // We are not stopped yet
            {
                ofPoint brake = -velocity;
                const float dtScale = std::clamp(static_cast<float>(ofGetLastFrameTime()) * 60.0f, 0.1f, 3.0f);
                const float maxStep = std::min(velocityIncreaseStep, velocity.length() / std::max(dtScale, 0.1f));
                brake.limit(maxStep);
                applyVelocityChange(brake);
            } else {
                velocity = ofPoint(0);
                setWait = true;
                waitCounter = 0;
                waitTime = ofRandom(minWaitingTime, maxWaitingTime);
                if (beach)
                    waitTime = 0;
            }
        }
    }
}

void Rabbit::draw()//, std::vector<ofVec2f> forces)
{
    ofPushStyle();
    ofPushMatrix();
    ofTranslate(projectorCoord);
	if (DrawFlipped)
		ofRotateDeg(180 + angle);
	else
		ofRotateDeg(angle);

    // Rabbit scale
    float sc = 1;
    
    ofFill();
    ofSetLineWidth(1.0);  // Line widths apply to polylines
    
    ofColor c1 = ofColor(255);
    ofColor c2 = ofColor(0);
    if (mother)
    {
        float hsb = (255.0f / 50.0f) * std::abs(std::fmod(ofGetElapsedTimef() * 50.0f, 100.0f) - 50.0f);
        c1.setHsb(static_cast<int>(hsb), 255, 255); // rainbow
        c2.setHsb(255 - static_cast<int>(hsb), 255, 255);
    }
    
    ofSetColor(c1);
    bodyMesh.draw();
    
    ofSetColor(c2);
    ofDrawCircle(-19*sc, 0, 2*sc);

    ofSetColor(c2);
    headMesh.draw();
    
    ofSetColor(c1);
    ofDrawCircle(8.5*sc, 0, 1*sc);

    ofPopMatrix();
    ofPopStyle();
}


void Shark::setup()
{
	minborderDist = 50;
	internalBorders = borders;
	if (borders.width > minborderDist && borders.height > minborderDist)
		internalBorders.scaleFromCenter((borders.width - minborderDist) / borders.width, (borders.height - minborderDist) / borders.height);

	wanderR = 10;         // Radius for our "wander circle"
	wanderD = 80;         // Distance for our "wander circle"
	change = 0.3;

	desiredseparation = 10;
	maxRotation = 30;
	float minSize = 6;
	float maxSize = 10;
	size = ofRandom(minSize, maxSize);
	hunger = 0;
	isHunting = false;
	prayID = -1;
	timeAtLastMeal = GetTimeStamp();
	timeAtHuntStart = timeAtLastMeal;
	setSizeAndSpeed(size);
}


void Shark::locatePray(std::vector<Fish>& vehicles)
{
	int huntRadius = size * 3;

	prayID = -1;
	double praySize = 3.0; // Minimum size to hunt 
	for (size_t i = 0; i < vehicles.size(); i++)
	{
		float d = (location - vehicles[i].getLocation()).length();
		if ((d >= 0) && (d < huntRadius)) 
		{
			if (vehicles[i].getSize() > praySize)
			{
				praySize = vehicles[i].getSize();
				prayID = static_cast<int>(i);
			}
		}
	}
	if (prayID != -1)
	{
		isHunting = true;
		timeAtHuntStart = GetTimeStamp();
	}
	else
	{
		isHunting = false;
	}
}

//// Same as pursuit
// https://gamedevelopment.tutsplus.com/tutorials/understanding-steering-behaviors-pursuit-and-evade--gamedev-2946
ofPoint Shark::huntEffect(std::vector<Fish>& vehicles)
{
	if (prayID < 0 || prayID >= static_cast<int>(vehicles.size()) || GetTimeStamp() - timeAtHuntStart > 10)
	{
		// Something happened to the target or you have been hunting for too long
		prayID = -1;
		isHunting = false;
		return ofPoint(0, 0);
	}

	ofPoint targetLoc = vehicles[prayID].getLocation();
	ofPoint targetVel = vehicles[prayID].getVelocity();
	float targetSize = vehicles[prayID].getSize();

	float d = (location - targetLoc).length();
	if (d < (targetSize+size) / 2)
	{
		// eat the fish!
		const int t = GetTimeStamp();
		hunger -= static_cast<int>(std::round(targetSize));
		timeAtLastMeal = std::min(t, timeAtLastMeal + static_cast<int>(std::round(targetSize * 5.0f)));
		vehicles[prayID].reSpawn(vehicles);

		if (hunger <= 0)
		{
			hunger = 0;
			isHunting = false;
			prayID = -1;
			timeAtLastMeal = t;
		}
		else
		{
			locatePray(vehicles);
		}

		return ofPoint(0, 0);
	}

	float T = (topSpeed > 1e-6f) ? (d / topSpeed) : 0.0f;
	ofPoint futureLoc = targetLoc + targetVel * T;

	return arrivalEffect(futureLoc);
}

void Shark::setSizeAndSpeed(double sz)
{
	size = sz;

	topSpeed = size / 4;
	maxVelocityChange = size / 8;

	// Chill speed
	if (!isHunting)
	{
		topSpeed = size / 12;
		maxVelocityChange = size / 20;
	}
}

// Very expensive N^2 - could be speeded up using a spatial search structure
ofPoint Shark::locateDensestFishPopulation(std::vector<Fish>& vehicles)
{
	const double searchRadSq = 30.0 * 30.0;

	double maxDens = -1;
	int maxIdx = -1;
	for (size_t i = 0; i < vehicles.size(); i++)
	{
		double density = 0;
		for (size_t j = 0; j < vehicles.size(); j++)
		{
			if (i != j)
			{
				const float dSq = (vehicles[i].getLocation() - vehicles[j].getLocation()).lengthSquared();
				if (dSq < searchRadSq)
				{
					density += vehicles[j].getSize();
				}
			}
		}
		if (density > maxDens)
		{
			maxDens = density;
			maxIdx = static_cast<int>(i);
		}
	}
	if (maxIdx < 0)
	{
		// Something is wrong...
		return location;
	}

	return vehicles[maxIdx].getLocation();
}

void Shark::reSpawn(std::vector<Fish>& vehicles)
{
	location = locateDensestFishPopulation(vehicles);
	float minSize = 6;
	float maxSize = 10;
	hunger = 0;
	isHunting = false;
	prayID = -1;
	huntF.set(0, 0);
	timeAtLastMeal = GetTimeStamp();

	size = ofRandom(minSize, maxSize);
	setSizeAndSpeed(size);
}

void Shark::applyBehaviours(std::vector<Fish>& vehicles)
{
	updateBeachDetection();

	setSizeAndSpeed(size);
	huntF.set(0, 0);
	if (!isHunting)
	{
		int t = GetTimeStamp();
		hunger = (t - timeAtLastMeal) / 5;
		if (hunger > 5)
		{
			if (ofRandom(100) < 10)
			{
				locatePray(vehicles);
			}
		}
	}
	
	if (isHunting)
	{
		huntF = huntEffect(vehicles);
	}

	if (hunger > size * 3)
	{
		// Die of hunger
		reSpawn(vehicles);
	}


	//alignF = 0.5 * alignEffect(vehicles);
	//cohesionF = 0.2 * cohesionEffect(vehicles);
	//separateF = separateEffect(vehicles);
	seekF = ofVec2f(0);
	//if (seekMother)
	//	seekF = seekMotherEffect();
	bordersF = bordersEffect();
	slopesF = slopesEffect();
	wanderF = wanderEffect();

	//    separateF*=1;//2;
	seekF *= 1;
	bordersF *= 2;
	slopesF *= 2;//2;
	wanderF *= 0.8;
	huntF *= 1.0;

	if (beach) {
		applyVelocityChange(slopesF);
	}
	if (border) {
		applyVelocityChange(bordersF);
	}
	//applyVelocityChange(separateF);
	//applyVelocityChange(alignF);
	//applyVelocityChange(cohesionF);
	applyVelocityChange(huntF);

	if (seekF.lengthSquared() == 0) {
		applyVelocityChange(wanderF);
	}
	else {
		applyVelocityChange(seekF);
	}
}

void Shark::draw()
{
	ofPushStyle();
	ofPushMatrix();
	ofTranslate(projectorCoord);
	if (DrawFlipped)
		ofRotateDeg(180 + angle);
	else
		ofRotateDeg(angle);

	// Compute tail angle safely using smoothly integrated phase
	float nv = 0.5f;
	float tailangle = nv / 25.0f * (std::abs(tailPhase - 50.0f) - 25.0f);

	// Fish scale
	float sc = size;
	float tailSize = 1 * sc;
	float fishLength = 2 * sc;
	float fishHead = tailSize;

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


	ofColor c = ofColor(255);
	ofColor StomachCol = ofColor(255);
	if (isHunting)
	{
		// Red when hunting
		StomachCol = ofColor(255, 0, 0);
	}
	else if (hunger > size)
	{
		// Black grey when hungry
		StomachCol = ofColor(0, 0, 0);
	}
	else // not hunting or hungry - chill color
	{
		StomachCol = ofColor(255, 255, 255);
	}
	ofSetColor(c);
	ofFill();
	ofBeginShape();
	for (const auto& pt : fish.getVertices()) {
		ofVertex(pt.x, pt.y);
	}
	ofEndShape(true);
	fish.draw();
	ofSetColor(StomachCol);
	ofDrawCircle(0, 0, sc*0.5);
	ofPopMatrix();
	ofPopStyle();
}

ofPoint Shark::wanderEffect()
{
	ofPoint velocityChange, desired;

	wandertheta += ofRandom(-change, change);     // Randomly change wander theta

	ofPoint front = velocity;
	front.normalize();
	front *= wanderD;
	ofPoint circleloc = location + front;

	float h = std::atan2(front.y, front.x); // Heading in radians

	ofPoint circleOffSet = ofPoint(wanderR*cos(wandertheta + h), wanderR*sin(wandertheta + h));
	ofPoint target = circleloc + circleOffSet;

	desired = target - location;
	desired.normalize();
	desired *= topSpeed;

	velocityChange = desired - velocity;
	velocityChange.limit(maxVelocityChange);

	return velocityChange;
}

DangerousBOID::DangerousBOID(ofPoint loc, ofPoint vel, double sz)
{
	location = loc;
	velocity = vel;
	size = sz;
}
