// GPS Tracker Cloud Functions
// =======================================================================
// Simple HTTP API for GPS tracker communication
// No authentication for MVP - will add security later
// =======================================================================

const functions = require('firebase-functions');
const admin = require('firebase-admin');

admin.initializeApp();
const db = admin.firestore();

// =======================================================================
// CORS Configuration (allows requests from anywhere)
// =======================================================================
const cors = require('cors')({origin: true});

// =======================================================================
// API: Send Command (from iOS app)
// =======================================================================
// POST /sendCommand
// Body: { "command": "WIFI" }
// =======================================================================
exports.sendCommand = functions.https.onRequest((req, res) => {
  cors(req, res, async () => {
    try {
      console.log('[API] Received command:', req.body);
      
      const { command } = req.body;
      
      if (!command) {
        return res.status(400).json({ error: 'Command required' });
      }
      
      // Store command in Firestore
      await db.collection('commands').doc('latest').set({
        command: command,
        timestamp: admin.firestore.FieldValue.serverTimestamp(),
        processed: false,
        createdAt: new Date().toISOString()
      });
      
      console.log('[API] Command stored:', command);
      
      res.json({ 
        success: true,
        command: command,
        message: 'Command queued for tracker'
      });
      
    } catch (error) {
      console.error('[API] Error:', error);
      res.status(500).json({ error: error.message });
    }
  });
});

// =======================================================================
// API: Get Latest Command (from ESP32 tracker)
// =======================================================================
// GET /getCommand
// Returns: { "command": "WIFI" } or { "command": null }
// =======================================================================
exports.getCommand = functions.https.onRequest((req, res) => {
  cors(req, res, async () => {
    try {
      console.log('[API] Tracker polling for commands...');
      
      const commandDoc = await db.collection('commands').doc('latest').get();
      
      if (!commandDoc.exists) {
        console.log('[API] No commands found');
        return res.json({ command: null });
      }
      
      const commandData = commandDoc.data();
      
      // Only return unprocessed commands
      if (commandData.processed) {
        console.log('[API] Command already processed');
        return res.json({ command: null });
      }
      
      // Mark as processed
      await db.collection('commands').doc('latest').update({
        processed: true,
        processedAt: admin.firestore.FieldValue.serverTimestamp()
      });
      
      console.log('[API] Returning command:', commandData.command);
      
      res.json({ 
        command: commandData.command,
        timestamp: commandData.createdAt
      });
      
    } catch (error) {
      console.error('[API] Error:', error);
      res.status(500).json({ error: error.message });
    }
  });
});

// =======================================================================
// API: Post Location (from ESP32 tracker)
// =======================================================================
// POST /postLocation
// Body: { "latitude": 32.759, "longitude": -117.146, ... }
// =======================================================================
exports.postLocation = functions.https.onRequest((req, res) => {
  cors(req, res, async () => {
    try {
      console.log('[API] Received location:', req.body);
      
      const locationData = {
        ...req.body,
        timestamp: admin.firestore.FieldValue.serverTimestamp(),
        receivedAt: new Date().toISOString()
      };
      
      // Store in locations collection (for history)
      const locationRef = await db.collection('locations').add(locationData);
      
      // Update "latest" for quick access
      await db.collection('locations').doc('latest').set(locationData);
      
      console.log('[API] Location stored:', locationRef.id);
      
      res.json({ 
        success: true,
        id: locationRef.id,
        message: 'Location saved'
      });
      
    } catch (error) {
      console.error('[API] Error:', error);
      res.status(500).json({ error: error.message });
    }
  });
});

// =======================================================================
// API: Get Latest Location (from iOS app)
// =======================================================================
// GET /getLocation
// Returns: { "latitude": 32.759, "longitude": -117.146, ... }
// =======================================================================
exports.getLocation = functions.https.onRequest((req, res) => {
  cors(req, res, async () => {
    try {
      console.log('[API] Fetching latest location...');
      
      const locationDoc = await db.collection('locations').doc('latest').get();
      
      if (!locationDoc.exists) {
        console.log('[API] No location found');
        return res.json({ error: 'No location available' });
      }
      
      const locationData = locationDoc.data();
      console.log('[API] Returning location');
      
      res.json(locationData);
      
    } catch (error) {
      console.error('[API] Error:', error);
      res.status(500).json({ error: error.message });
    }
  });
});

// =======================================================================
// API: Post Status (from ESP32 tracker)
// =======================================================================
// POST /postStatus
// Body: { "bleActive": true, "signal": 31, "battery": 85 }
// =======================================================================
exports.postStatus = functions.https.onRequest((req, res) => {
  cors(req, res, async () => {
    try {
      console.log('[API] Received status:', req.body);
      
      const statusData = {
        ...req.body,
        timestamp: admin.firestore.FieldValue.serverTimestamp(),
        updatedAt: new Date().toISOString()
      };
      
      // Store status
      await db.collection('status').doc('latest').set(statusData);
      
      console.log('[API] Status stored');
      
      res.json({ 
        success: true,
        message: 'Status updated'
      });
      
    } catch (error) {
      console.error('[API] Error:', error);
      res.status(500).json({ error: error.message });
    }
  });
});

// =======================================================================
// API: Get Status (from iOS app)
// =======================================================================
// GET /getStatus
// Returns: { "bleActive": true, "signal": 31, "battery": 85 }
// =======================================================================
exports.getStatus = functions.https.onRequest((req, res) => {
  cors(req, res, async () => {
    try {
      console.log('[API] Fetching status...');
      
      const statusDoc = await db.collection('status').doc('latest').get();
      
      if (!statusDoc.exists) {
        console.log('[API] No status found');
        return res.json({ error: 'No status available' });
      }
      
      const statusData = statusDoc.data();
      console.log('[API] Returning status');
      
      res.json(statusData);
      
    } catch (error) {
      console.error('[API] Error:', error);
      res.status(500).json({ error: error.message });
    }
  });
});

// =======================================================================
// API: Health Check
// =======================================================================
// GET /health
// Returns: { "status": "ok" }
// =======================================================================
exports.health = functions.https.onRequest((req, res) => {
  cors(req, res, () => {
    res.json({ 
      status: 'ok',
      service: 'GPS Tracker Cloud API',
      timestamp: new Date().toISOString()
    });
  });
});