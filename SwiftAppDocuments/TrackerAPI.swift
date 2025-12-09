//
//  TrackerAPI.swift
//  GPSTrackerApp
//
//  API service for communicating with Firebase Cloud Functions
//

import Foundation
import CoreLocation

// MARK: - API Configuration
struct APIConfig {
    // ⚠️ REPLACE WITH YOUR FIREBASE URL!
    static let baseURL = "https://us-central1-gps-tracker-cloud.cloudfunctions.net"
}

// MARK: - Data Models

// Firestore Timestamp object
struct FirestoreTimestamp: Codable {
    let _seconds: Int?
    let _nanoseconds: Int?
}

struct TrackerLocation: Codable {
    let latitude: Double
    let longitude: Double
    let accuracy: Double
    let source: String
    let receivedAt: String?
    let timestamp: FirestoreTimestamp?
    
    var coordinate: CLLocationCoordinate2D {
        CLLocationCoordinate2D(latitude: latitude, longitude: longitude)
    }
    
    var formattedAccuracy: String {
        if accuracy < 100 {
            return String(format: "%.1f m", accuracy)
        } else if accuracy < 1000 {
            return String(format: "%.0f m", accuracy)
        } else {
            return String(format: "%.1f km", accuracy / 1000)
        }
    }
    
    var qualityRating: String {
        if accuracy < 50 { return "Excellent" }
        if accuracy < 200 { return "Good" }
        if accuracy < 1000 { return "Fair" }
        return "Poor"
    }
    
    var qualityColor: String {
        if accuracy < 50 { return "green" }
        if accuracy < 200 { return "blue" }
        if accuracy < 1000 { return "orange" }
        return "red"
    }
}

struct TrackerStatus: Codable {
    let battery: Int?
    let signal: Int?
    let bleActive: Bool?
    let updatedAt: String?
    let timestamp: FirestoreTimestamp?
    
    var batteryPercentage: String {
        guard let battery = battery else { return "Unknown" }
        return "\(battery)%"
    }
    
    var signalBars: Int {
        guard let signal = signal else { return 0 }
        // Convert 0-31 scale to 0-4 bars
        if signal >= 25 { return 4 }
        if signal >= 18 { return 3 }
        if signal >= 10 { return 2 }
        if signal >= 5 { return 1 }
        return 0
    }
}

struct CommandResponse: Codable {
    let success: Bool
    let command: String?
    let message: String?
}

struct HealthResponse: Codable {
    let status: String
    let service: String?
    let timestamp: String?
}

// MARK: - API Errors

enum APIError: Error, LocalizedError {
    case invalidURL
    case networkError(Error)
    case invalidResponse
    case serverError(Int)
    case decodingError(Error)
    
    var errorDescription: String? {
        switch self {
        case .invalidURL:
            return "Invalid URL"
        case .networkError(let error):
            return "Network error: \(error.localizedDescription)"
        case .invalidResponse:
            return "Invalid response from server"
        case .serverError(let code):
            return "Server error: \(code)"
        case .decodingError(let error):
            return "Data error: \(error.localizedDescription)"
        }
    }
}

// MARK: - Tracker API Service

class TrackerAPI: ObservableObject {
    static let shared = TrackerAPI()
    
    @Published var isLoading = false
    @Published var lastError: String?
    
    private let session: URLSession
    
    init() {
        let config = URLSessionConfiguration.default
        config.timeoutIntervalForRequest = 30
        config.timeoutIntervalForResource = 60
        self.session = URLSession(configuration: config)
    }
    
    // MARK: - Health Check
    
    func checkHealth() async throws -> Bool {
        let url = URL(string: "\(APIConfig.baseURL)/health")!
        let (data, response) = try await session.data(from: url)
        
        guard let httpResponse = response as? HTTPURLResponse,
              httpResponse.statusCode == 200 else {
            return false
        }
        
        let health = try JSONDecoder().decode(HealthResponse.self, from: data)
        return health.status == "ok"
    }
    
    // MARK: - Send Command
    
    func sendCommand(_ command: String) async throws -> CommandResponse {
        await MainActor.run { self.isLoading = true }
        defer { Task { @MainActor in self.isLoading = false } }
        
        guard let url = URL(string: "\(APIConfig.baseURL)/sendCommand") else {
            throw APIError.invalidURL
        }
        
        var request = URLRequest(url: url)
        request.httpMethod = "POST"
        request.setValue("application/json", forHTTPHeaderField: "Content-Type")
        
        let body = ["command": command]
        request.httpBody = try JSONEncoder().encode(body)
        
        do {
            let (data, response) = try await session.data(for: request)
            
            guard let httpResponse = response as? HTTPURLResponse else {
                throw APIError.invalidResponse
            }
            
            guard httpResponse.statusCode == 200 else {
                throw APIError.serverError(httpResponse.statusCode)
            }
            
            let commandResponse = try JSONDecoder().decode(CommandResponse.self, from: data)
            
            await MainActor.run { self.lastError = nil }
            return commandResponse
            
        } catch let error as APIError {
            await MainActor.run { self.lastError = error.localizedDescription }
            throw error
        } catch {
            await MainActor.run { self.lastError = error.localizedDescription }
            throw APIError.networkError(error)
        }
    }
    
    // MARK: - Get Location
    
    func getLocation() async throws -> TrackerLocation {
        await MainActor.run { self.isLoading = true }
        defer { Task { @MainActor in self.isLoading = false } }
        
        guard let url = URL(string: "\(APIConfig.baseURL)/getLocation") else {
            throw APIError.invalidURL
        }
        
        do {
            let (data, response) = try await session.data(from: url)
            
            guard let httpResponse = response as? HTTPURLResponse else {
                throw APIError.invalidResponse
            }
            
            guard httpResponse.statusCode == 200 else {
                throw APIError.serverError(httpResponse.statusCode)
            }
            
            let location = try JSONDecoder().decode(TrackerLocation.self, from: data)
            
            await MainActor.run { self.lastError = nil }
            return location
            
        } catch let error as APIError {
            await MainActor.run { self.lastError = error.localizedDescription }
            throw error
        } catch let error as DecodingError {
            await MainActor.run { self.lastError = "No location data yet" }
            throw APIError.decodingError(error)
        } catch {
            await MainActor.run { self.lastError = error.localizedDescription }
            throw APIError.networkError(error)
        }
    }
    
    // MARK: - Get Status
    
    func getStatus() async throws -> TrackerStatus {
        guard let url = URL(string: "\(APIConfig.baseURL)/getStatus") else {
            throw APIError.invalidURL
        }
        
        let (data, response) = try await session.data(from: url)
        
        guard let httpResponse = response as? HTTPURLResponse,
              httpResponse.statusCode == 200 else {
            throw APIError.invalidResponse
        }
        
        return try JSONDecoder().decode(TrackerStatus.self, from: data)
    }
}
