#include <iostream>
#include <fstream>
#include <vector>
#include <map>
#include <unordered_map>
#include <set>
#include <string>
#include <tuple>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <chrono>
using namespace std;

// Type definitions to make code more readable
using Position = tuple<int, int, int>;

// Cell struct to replace map-based board
struct Cell {
    Position pos;
    string content;
    
    Cell(Position p, string c) : pos(p), content(c) {}
};

using Board = vector<Cell>;

using Stats = tuple<int, int, int>; // Player: Gold, Shield, Rockets
                                   // Enemy: Alive or not, Gold, Shield

// Direction vectors for hexagonal grid - using array instead of map
const Position DIR_E = {1, 0, -1};
const Position DIR_NE = {1, -1, 0};
const Position DIR_NW = {0, -1, 1};
const Position DIR_W = {-1, 0, 1};
const Position DIR_SW = {-1, 1, 0};
const Position DIR_SE = {0, 1, -1};

// Direction lookup using arrays instead of map
const string DIRECTION_NAMES[] = {"E", "NE", "NW", "W", "SW", "SE"};
const Position DIRECTION_VECTORS[] = {DIR_E, DIR_NE, DIR_NW, DIR_W, DIR_SW, DIR_SE};
const int NUM_DIRECTIONS = 6;
int DEPTH = 4;
int TURNS = -1;

// Function declarations
bool in_hexagon(int q, int r, int s, int N);
vector<string> read_tokens(ifstream& file);
Position choose_random_starting_position(int N, int team, const set<Position>& non_empty);
tuple<string, vector<Position>> choose_move(int N, int K, Board board, 
                                   vector<int> player_state,
                                   vector<int> enemy1_state, 
                                   vector<int> enemy2_state);
tuple<tuple<double, double, double>, vector<string>> maxn(int N, int K, int turns_left, 
                                                     Board board, int aggressive,
                                                     Position player_pos, Stats player_stats,
                                                     Position enemy1_pos, Stats enemy1_stats,
                                                     Position enemy2_pos, Stats enemy2_stats,
                                                     int player_turn, int depth);
tuple<double, double, double> evaluate_player(int N, int K, int player_turn, const Board& board, int aggressive,
                                     Position player_pos, Stats player_stats, 
                                     Position enemy1_pos, Stats enemy1_stats, 
                                     Position enemy2_pos, Stats enemy2_stats);
tuple<double, double, double> evaluate_enemy(int N, int K, int player_turn, const Board& board, int aggressive,
                                        Position player_pos, Stats player_stats, 
                                        Position enemy1_pos, Stats enemy1_stats, 
                                        Position enemy2_pos, Stats enemy2_stats);
float hex_distance(const Position& pos1, const Position& pos2);
Position apply_direction(const Position& pos, const string& direction);
string get_direction(const Position& from_pos, const Position& to_pos);
vector<Position> get_moves(const Board& board, int N, const Position& player_pos);

// Helper function to find cell content at a position
string get_cell_content(const Board& board, const Position& pos) {
    for (const auto& cell : board) {
        if (cell.pos == pos) {
            return cell.content;
        }
    }
    return "";  // Return empty string if position not found
}

// Helper function to find cell index in board
int find_cell_index(const Board& board, const Position& pos) {
    for (size_t i = 0; i < board.size(); i++) {
        if (board[i].pos == pos) {
            return i;
        }
    }
    return -1;  // Return -1 if position not found
}

// Global position history
vector<Position> position_history;

// Read tokens from a file line
vector<string> read_tokens(ifstream& file) {
    string line;
    getline(file, line);
    vector<string> tokens;
    istringstream iss(line);
    string token;
    while (iss >> token) {
        tokens.push_back(token);
    }
    return tokens;
}

// Add this function to calculate the immediate value of a position
double calculate_position_value(const Board& board, 
                               const Position& pos,
                               const Position& player_pos,
                               bool has_shield,
                               const Position& enemy1_pos,
                               const Position& enemy2_pos,
                               int aggressive) {
    double value = 0.0;
    
    // Check if this position has any valuable items
    int cell_idx = find_cell_index(board, pos);
    if (cell_idx != -1) {
        string content = board[cell_idx].content;
        if (content == "S" && !has_shield) {
            value += 500.0;  // High value for shield
        } else if (content == "D" && !has_shield) {
            value -= 1000.0; // Avoid danger without shield
        } else if (isdigit(content[0])) {
            value += stoi(content) * 50.0;  // Value based on gold amount
        }
    }
    
    // Avoid previously visited positions
    for (const auto& hist_pos : position_history) {
        if (pos == hist_pos) {
            value -= 200.0;
            break;
        }
    }
    
    // Consider distance to enemies based on aggressive mode
    float dist_enemy1 = hex_distance(pos, enemy1_pos);
    float dist_enemy2 = hex_distance(pos, enemy2_pos);
    
    if (aggressive > 0) {
        // Reward being closer to enemies in aggressive mode
        value += 100.0 / (dist_enemy1 + 1.0);
        value += 100.0 / (dist_enemy2 + 1.0);
    } else if (aggressive < 0) {
        // Reward being farther from enemies in defensive mode
        value += dist_enemy1 * 20.0;
        value += dist_enemy2 * 20.0;
    }
    
    return value;
}

// Add this function to detect oscillation and choose a value-directed move
bool detect_oscillation_and_choose_direction(const Board& board,
                                           const Position& player_pos,
                                           const Stats& player_stats,
                                           const Position& enemy1_pos,
                                           const Stats& enemy1_stats,
                                           const Position& enemy2_pos,
                                           const Stats& enemy2_stats,
                                           int aggressive,
                                           int N,
                                           string& chosen_direction) {
    // Check for oscillation patterns
    bool oscillation_detected = false;
    
    if (position_history.size() >= 4) {
        // Check for A-B-A-B pattern
        size_t hsize = position_history.size();
        if (position_history[hsize-1] == position_history[hsize-3] &&
            position_history[hsize-2] == position_history[hsize-4]) {
            oscillation_detected = true;
        }
    }
    
    if (position_history.size() >= 6) {
        // Check for A-B-C-A-B-C pattern
        size_t hsize = position_history.size();
        if (position_history[hsize-1] == position_history[hsize-4] &&
            position_history[hsize-2] == position_history[hsize-5] &&
            position_history[hsize-3] == position_history[hsize-6]) {
            oscillation_detected = true;
        }
    }
    
    // Check for repeated positions (more than 2 occurrences)
    int max_repeats = 0;
    for (const auto& pos : position_history) {
        int count = 0;
        for (const auto& p : position_history) {
            if (p == pos) count++;
        }
        max_repeats = max(max_repeats, count);
    }
    
    if (max_repeats >= 3) {
        oscillation_detected = true;
    }
    
    if (oscillation_detected) {
        // Find the most valuable direction
        vector<Position> possible_moves = get_moves(board, N, player_pos);
        
        // Remove positions that would cause collisions with enemies
        vector<Position> filtered_moves;
        for (const auto& move : possible_moves) {
            if ((get<0>(enemy1_stats) == 1 && move == enemy1_pos) || 
                (get<0>(enemy2_stats) == 1 && move == enemy2_pos)) {
                continue;
            }
            filtered_moves.push_back(move);
        }
        
        if (filtered_moves.empty()) {
            return false; // No valid moves available
        }
        
        // Calculate values for all possible moves
        Position best_move = filtered_moves[0];
        double best_value = calculate_position_value(board, best_move, player_pos, 
                                                   get<1>(player_stats), 
                                                   enemy1_pos, enemy2_pos, aggressive);
        
        for (size_t i = 1; i < filtered_moves.size(); i++) {
            double value = calculate_position_value(board, filtered_moves[i], player_pos, 
                                                  get<1>(player_stats),
                                                  enemy1_pos, enemy2_pos, aggressive);
            if (value > best_value) {
                best_value = value;
                best_move = filtered_moves[i];
            }
        }
        
        // Choose the direction with highest value
        chosen_direction = get_direction(player_pos, best_move);
        return true;
    }
    
    return false;
}

// Check if coordinates are within the hexagonal board
bool in_hexagon(int q, int r, int s, int N) {
    return (q + r + s == 0) && (max({abs(q), abs(r), abs(s)}) <= N);
}

// Choose a starting position based on team
Position choose_random_starting_position(int N, int team, const set<Position>& non_empty) {
    vector<Position> candidates;
    // Iterate over all valid cells in the map according to Cube coordinates system
    for (int q = -N; q <= N; q++) {
        for (int r = -N; r <= N; r++) {
            int s = -q - r;
            if (!in_hexagon(q, r, s, N)) {
                continue;
            }
            // Condition based on team:
            if (team == 1 && !(q > 0 && 0 > r)) {
                continue;
            }
            if (team == 2 && !(r > 0 && 0 > s)) {
                continue;
            }
            if (team == 3 && !(s > 0 && 0 > q)) {
                continue;
            }
            // The cell must be empty (not in non_empty)
            if (non_empty.find({q, r, s}) != non_empty.end()) {
                continue;
            }
            candidates.push_back({q, r, s});
        }
    }
    if (!candidates.empty()) {
        return candidates[rand() % candidates.size()];
    }
    return {0, 0, 0};
}

// Calculate the hex distance between two positions
float hex_distance(const Position& pos1, const Position& pos2) {
    return max({
        abs(get<0>(pos1) - get<0>(pos2)), 
        abs(get<1>(pos1) - get<1>(pos2)), 
        abs(get<2>(pos1) - get<2>(pos2))
    });
}

// Choose a starting position that's closest to shields
Position choose_shield_focused_starting_position(int N, int team, const set<Position>& non_empty, const vector<pair<Position, string>>& board_content) {
    vector<Position> shields;
    
    // Find all shields on the board
    for (const auto& [pos, content] : board_content) {
        if (content == "S") {
            shields.push_back(pos);
        }
    }
    
    // If no shields found, fall back to random selection
    if (shields.empty()) {
        return choose_random_starting_position(N, team, non_empty);
    }
    
    // Find all valid starting positions based on team constraints
    vector<Position> valid_positions;
    for (int q = -N; q <= N; q++) {
        for (int r = -N; r <= N; r++) {
            int s = -q - r;
            if (!in_hexagon(q, r, s, N)) {
                continue;
            }
            
            // Team-specific constraints
            if (team == 1 && !(q > 0 && 0 > r)) {
                continue;
            }
            if (team == 2 && !(r > 0 && 0 > s)) {
                continue;
            }
            if (team == 3 && !(s > 0 && 0 > q)) {
                continue;
            }
            
            // The cell must be empty
            if (non_empty.find({q, r, s}) != non_empty.end()) {
                continue;
            }
            
            valid_positions.push_back({q, r, s});
        }
    }
    
    if (valid_positions.empty()) {
        return {0, 0, 0}; // Fallback if no valid positions
    }
    
    // Find position with minimum distance to any shield
    Position best_pos = valid_positions[0];
    float min_distance = 1000.0;
    
    for (const auto& pos : valid_positions) {
        // Find distance to closest shield
        float closest_shield_dist = 1000.0;
        for (const auto& shield_pos : shields) {
            float dist = hex_distance(pos, shield_pos);
            closest_shield_dist = min(closest_shield_dist, dist);
        }
        
        // Update if this position is closer to a shield
        if (closest_shield_dist < min_distance) {
            min_distance = closest_shield_dist;
            best_pos = pos;
        }
    }
    
    return best_pos;
}

// Apply a direction to a position to get a new position
Position apply_direction(const Position& pos, const string& direction) {
    if (direction == "O") {  // Stay in place
        return pos;
    }
    
    int q = get<0>(pos);
    int r = get<1>(pos);
    int s = get<2>(pos);
    
    for (int i = 0; i < NUM_DIRECTIONS; i++) {
        if (DIRECTION_NAMES[i] == direction) {
            auto& [dq, dr, ds] = DIRECTION_VECTORS[i];
            return {q + dq, r + dr, s + ds};
        }
    }
    
    return pos;  // Default if direction not found
}

// Convert from position and to position into a direction string
string get_direction(const Position& from_pos, const Position& to_pos) {
    int dq = get<0>(to_pos) - get<0>(from_pos);
    int dr = get<1>(to_pos) - get<1>(from_pos);
    int ds = get<2>(to_pos) - get<2>(from_pos);
    
    for (int i = 0; i < NUM_DIRECTIONS; i++) {
        auto [direction_dq, direction_dr, direction_ds] = DIRECTION_VECTORS[i];
        if (make_tuple(dq, dr, ds) == make_tuple(direction_dq, direction_dr, direction_ds)) {
            return DIRECTION_NAMES[i];
        }
    }
    
    return "O";  // Default if no matching direction found
}

// Get all valid moves from the current position
vector<Position> get_moves(const Board& board, int N, const Position& player_pos) {
    int q = get<0>(player_pos);
    int r = get<1>(player_pos);
    int s = get<2>(player_pos);
    vector<Position> valid_moves;
    
    // Check each of the six directions
    for (int i = 0; i < NUM_DIRECTIONS; i++) {
        auto [dq, dr, ds] = DIRECTION_VECTORS[i];
        int new_q = q + dq;
        int new_r = r + dr;
        int new_s = s + ds;
        
        // Check if the new position is within the hexagon boundary
        if (in_hexagon(new_q, new_r, new_s, N)) {
            valid_moves.push_back({new_q, new_r, new_s});
        }
    }
    
    valid_moves.push_back({q, r, s});  // Add current position (stay in place)
    return valid_moves;
}

// Evaluation function for maxn algorithm
tuple<double, double, double> evaluate_player(int N, int K, int player_turn, const Board& board, int aggressive,
                                     Position player_pos, Stats player_stats, 
                                     Position enemy1_pos, Stats enemy1_stats, 
                                     Position enemy2_pos, Stats enemy2_stats) {
    // Player utility factors
    double player_utility = get<0>(player_stats) * 10.0;  // Gold value
    if (get<1>(player_stats)) {  // Has shield
        player_utility += 50.0;
    }
    
    // Enemy1 utility factors
    double enemy1_utility = get<1>(enemy1_stats) * 10.0;  // Gold value
    if (get<2>(enemy1_stats)) {  // Has shield
        enemy1_utility += 50.0;
    }
    
    // Enemy2 utility factors
    double enemy2_utility = get<1>(enemy2_stats) * 10.0;  // Gold value
    if (get<2>(enemy2_stats)) {  // Has shield
        enemy2_utility += 50.0;
    }

    // Proximity to valuable items
    for (const auto& cell : board) {
        const auto& pos = cell.pos;
        const auto& content = cell.content;
        
        if (content == "S") {  // Shield
            // Closer is better
            float player_dist = hex_distance(player_pos, pos);
            float enemy1_dist = hex_distance(enemy1_pos, pos);
            float enemy2_dist = hex_distance(enemy2_pos, pos);
            
            // Add inverse distance utility (closer = better)
            player_utility += 15.0 / (player_dist + 0.1);
            enemy1_utility += 15.0 / (enemy1_dist + 0.1);
            enemy2_utility += 15.0 / (enemy2_dist + 0.1);

        } else if (content.size() > 0 && isdigit(content[0])) {  // Gold
            int value = stoi(content);
            float player_dist = hex_distance(player_pos, pos);
            float enemy1_dist = hex_distance(enemy1_pos, pos);
            float enemy2_dist = hex_distance(enemy2_pos, pos);
            
            // Add value-weighted inverse distance utility
            player_utility += (value * 5.0) / (player_dist + 0.1);
            enemy1_utility += (value * 5.0) / (enemy1_dist + 0.1);
            enemy2_utility += (value * 5.0) / (enemy2_dist + 0.1);
        }
    }

    // Move toward mid, camping for treasure
    Position mid_pos = {0, 0, 0};
    if(K <= 0.45 * TURNS && K >= 0.30 * TURNS){
        float player_mid_distance = hex_distance(player_pos, mid_pos);
        player_utility += 5000 / (player_mid_distance + 0.1);
    }
    
    if(aggressive == 1){
        // Move toward the target
        Position target_pos;
        if (get<1>(enemy1_stats) > get<1>(enemy2_stats)) {
            target_pos = enemy1_pos;
        } else {
            target_pos = enemy2_pos;
        }

        
        if (K <= TURNS * 0.2) {
            float player_target_distance = hex_distance(player_pos, target_pos);
            player_utility += 3000.0 / (player_target_distance + 0.1);
        }
    } else if(aggressive == -1){
        // Move away from the enemies
        if (K <= TURNS * 0.2) {
            float player_enemy1_distance = hex_distance(player_pos, enemy1_pos);
            player_utility += player_enemy1_distance * 2000.0;
            
            float player_enemy2_distance = hex_distance(player_pos, enemy2_pos);
            player_utility += player_enemy2_distance * 2000.0;
        }
    }
    

    // Add penalty for revisiting recent positions
    int repetition_count = 0;
    for (const auto& pos : position_history) {
        if (pos == player_pos) {
            repetition_count++;
        }
    }
    if (repetition_count > 0) {
        // Apply increasingly severe penalty for positions we've visited multiple times
        player_utility -= repetition_count * 50.0;
    }

    // Penalize back-and-forth oscillation patterns
    if (position_history.size() >= 4) {
        // Check for A-B-A-B pattern
        size_t hsize = position_history.size();
        if (position_history[hsize-1] == position_history[hsize-3] &&
            position_history[hsize-2] == position_history[hsize-4]) {
            player_utility -= 300.0;  // Strong penalty for detected oscillation
        }
        
        // Also check for A-B-C-A-B-C pattern if enough history
        if (position_history.size() >= 6) {
            if (position_history[hsize-1] == position_history[hsize-4] &&
                position_history[hsize-2] == position_history[hsize-5] &&
                position_history[hsize-3] == position_history[hsize-6]) {
                player_utility -= 500.0;  // Even stronger penalty for 3-cycle
            }
        }
    }
    
    
    return {player_utility, enemy1_utility, enemy2_utility};
}

tuple<double, double, double> evaluate_enemy(int N, int K, int player_turn, const Board& board, int aggressive,
                                     Position player_pos, Stats player_stats, 
                                     Position enemy1_pos, Stats enemy1_stats, 
                                     Position enemy2_pos, Stats enemy2_stats) {
    // Player utility factors
    double player_utility = get<0>(player_stats) * 10.0;  // Gold value
    if (get<1>(player_stats)) {  // Has shield
        player_utility += 50.0;
    }
    
    // Enemy1 utility factors
    double enemy1_utility = get<1>(enemy1_stats) * 10.0;  // Gold value
    if (get<2>(enemy1_stats)) {  // Has shield
        enemy1_utility += 50.0;
    }
    
    // Enemy2 utility factors
    double enemy2_utility = get<1>(enemy2_stats) * 10.0;  // Gold value
    if (get<2>(enemy2_stats)) {  // Has shield
        enemy2_utility += 50.0;
    }

    // Proximity to valuable items
    for (const auto& cell : board) {
        const auto& pos = cell.pos;
        const auto& content = cell.content;
        
        if (content == "S") {  // Shield
            // Closer is better
            float player_dist = hex_distance(player_pos, pos);
            float enemy1_dist = hex_distance(enemy1_pos, pos);
            float enemy2_dist = hex_distance(enemy2_pos, pos);
            
            // Add inverse distance utility (closer = better)
            player_utility += 15.0 / (player_dist + 0.1);
            enemy1_utility += 15.0 / (enemy1_dist + 0.1);
            enemy2_utility += 15.0 / (enemy2_dist + 0.1);

        } else if (content.size() > 0 && isdigit(content[0])) {  // Gold
            int value = stoi(content);
            float player_dist = hex_distance(player_pos, pos);
            float enemy1_dist = hex_distance(enemy1_pos, pos);
            float enemy2_dist = hex_distance(enemy2_pos, pos);
            
            // Add value-weighted inverse distance utility
            player_utility += (value * 5.0) / (player_dist + 0.1);
            enemy1_utility += (value * 5.0) / (enemy1_dist + 0.1);
            enemy2_utility += (value * 5.0) / (enemy2_dist + 0.1);
        }
    }

    // Calculating if any enemy would camp for the treasure
    Position mid_pos = {0, 0, 0};

    if(K <= 0.45 * TURNS && K >= 0.30 * TURNS){
        float enemy1_mid_distance = hex_distance(enemy1_pos, mid_pos);
        enemy1_utility += 5000 / (enemy1_mid_distance + 0.1);
    }

    if(K <= 0.45 * TURNS && K >= 0.30 * TURNS){
        float enemy2_mid_distance = hex_distance(enemy2_pos, mid_pos);
        enemy2_utility += 5000 / (enemy2_mid_distance + 0.1);
    }

    return {player_utility, enemy1_utility, enemy2_utility};
}

// Add a helper function at the beginning of your file, after your other function declarations
double get_player_utility(const tuple<double, double, double>& utilities, int player_turn) {
    if (player_turn == 0) return get<0>(utilities);
    if (player_turn == 1) return get<1>(utilities);
    return get<2>(utilities);  // player_turn == 2
}

// maxn algorithm implementation
tuple<tuple<double, double, double>, vector<string>> maxn(int N, int K, int turns_left, 
                                                     Board board, int aggressive,
                                                     Position player_pos, Stats player_stats,
                                                     Position enemy1_pos, Stats enemy1_stats,
                                                     Position enemy2_pos, Stats enemy2_stats,
                                                     int player_turn, int depth) {
    if (depth == 0 || turns_left == 0) {
        if(player_turn == 0){
            return {evaluate_player(N, K, player_turn, board, aggressive, player_pos, player_stats, 
                enemy1_pos, enemy1_stats, 
                enemy2_pos, enemy2_stats), vector<string>{"O", "O", "O"}};
        } else {
            return {evaluate_enemy(N, K, player_turn, board, aggressive, player_pos, player_stats, 
                enemy1_pos, enemy1_stats, 
                enemy2_pos, enemy2_stats), vector<string>{"O", "O", "O"}};
        }
    }
    
    // Set up for the current player's turn
    Position current_pos;
    Stats current_stats;
    
    if (player_turn == 0) {  // Player's turn
        current_pos = player_pos;
        current_stats = player_stats;
    } else if (player_turn == 1) {  // Enemy1's turn
        current_pos = enemy1_pos;
        current_stats = enemy1_stats;
    } else {  // Enemy2's turn
        current_pos = enemy2_pos;
        current_stats = enemy2_stats;
    }
    
    vector<Position> possible_moves = get_moves(board, N, current_pos);
    if (possible_moves.empty()) {
        if(player_turn == 0){
            return {evaluate_player(N, K, player_turn, board, aggressive, player_pos, player_stats, 
                enemy1_pos, enemy1_stats, 
                enemy2_pos, enemy2_stats), vector<string>{"O", "O", "O"}};
        } else {
            return {evaluate_enemy(N, K, player_turn, board, aggressive, player_pos, player_stats, 
                enemy1_pos, enemy1_stats, 
                enemy2_pos, enemy2_stats), vector<string>{"O", "O", "O"}};
        }
    }
    
    tuple<double, double, double> best_utility;
    vector<string> best_move{"O", "O", "O"};
    bool first_valid_move = true;

    for (const Position& move_pos : possible_moves) {
        string direction = get_direction(current_pos, move_pos);
        Board new_board = board;
        
        Position new_player_pos = player_pos;
        Stats new_player_stats = player_stats;
        Position new_enemy1_pos = enemy1_pos;
        Stats new_enemy1_stats = enemy1_stats;
        Position new_enemy2_pos = enemy2_pos;
        Stats new_enemy2_stats = enemy2_stats;
        
        // Apply move effects based on which player is moving
        if (player_turn == 0) {  // Player's turn
            new_player_pos = move_pos;
            
            // Handle cell content for player
            int cell_idx = find_cell_index(new_board, move_pos);
            if (cell_idx != -1) {
                string cell_content = new_board[cell_idx].content;
                if (cell_content == "S") {  // Shield
                    new_player_stats = {get<0>(new_player_stats), true, get<2>(new_player_stats)};
                    new_board.erase(new_board.begin() + cell_idx);
                } else if (cell_content == "D" && !get<1>(new_player_stats)) {  // Danger without shield
                    continue;  // Skip this move
                } else if (isdigit(cell_content[0])) {  // Gold
                    new_player_stats = {get<0>(new_player_stats) + stoi(cell_content), 
                                       get<1>(new_player_stats), 
                                       get<2>(new_player_stats)};
                    new_board.erase(new_board.begin() + cell_idx);
                }
            }
        } else if (player_turn == 1) {  // Enemy1's turn
            new_enemy1_pos = move_pos;
            
            // Handle cell content for enemy1
            int cell_idx = find_cell_index(new_board, move_pos);
            if (cell_idx != -1) {
                string cell_content = new_board[cell_idx].content;
                if (cell_content == "S") {  // Shield
                    new_enemy1_stats = {get<0>(new_enemy1_stats), 
                                       get<1>(new_enemy1_stats), 
                                       true};
                    new_board.erase(new_board.begin() + cell_idx);
                } else if (cell_content == "D" && !get<2>(new_enemy1_stats)) {  // Danger without shield
                    continue;  // Skip this move
                } else if (isdigit(cell_content[0])) {  // Gold
                    new_enemy1_stats = {get<0>(new_enemy1_stats), 
                                       get<1>(new_enemy1_stats) + stoi(cell_content), 
                                       get<2>(new_enemy1_stats)};
                    new_board.erase(new_board.begin() + cell_idx);
                }
            }
        } else {  // Enemy2's turn
            new_enemy2_pos = move_pos;
            
            // Handle cell content for enemy2
            int cell_idx = find_cell_index(new_board, move_pos);
            if (cell_idx != -1) {
                string cell_content = new_board[cell_idx].content;
                if (cell_content == "S") {  // Shield
                    new_enemy2_stats = {get<0>(new_enemy2_stats), 
                                       get<1>(new_enemy2_stats), 
                                       true};
                    new_board.erase(new_board.begin() + cell_idx);
                } else if (cell_content == "D" && !get<2>(new_enemy2_stats)) {  // Danger without shield
                    continue;  // Skip this move
                } else if (isdigit(cell_content[0])) {  // Gold
                    new_enemy2_stats = {get<0>(new_enemy2_stats), 
                                       get<1>(new_enemy2_stats) + stoi(cell_content), 
                                       get<2>(new_enemy2_stats)};
                    new_board.erase(new_board.begin() + cell_idx);
                }
            }
        }

        int next_player_turn = (player_turn + 1) % 3;
        int next_turns_left = (next_player_turn == 0) ? turns_left - 1 : turns_left;
        
        auto [utility, moves_from_recursion] = maxn(N, K, next_turns_left, new_board, aggressive,
                                                  new_player_pos, new_player_stats,
                                                  new_enemy1_pos, new_enemy1_stats,
                                                  new_enemy2_pos, new_enemy2_stats,
                                                  next_player_turn, depth - 1);
        
        // Update best utility based on current player's perspective
        if (first_valid_move || get_player_utility(utility, player_turn) > get_player_utility(best_utility, player_turn)) {
            best_utility = utility;
            best_move = moves_from_recursion;
            best_move[player_turn] = direction;
            first_valid_move = false;
        }
    }
    
    if (first_valid_move) {
        return {{0.0, 0.0, 0.0}, {"O", "O", "O"}};
    } else {
        return {best_utility, best_move};
    }
}

// Pruning MaxN
tuple<tuple<double, double, double>, vector<string>> pruning_maxn(int N, int K, int turns_left, 
                                                     Board board, int aggressive,
                                                     Position player_pos, Stats player_stats,
                                                     Position enemy1_pos, Stats enemy1_stats,
                                                     Position enemy2_pos, Stats enemy2_stats,
                                                     int player_turn, int depth,
                                                     double alpha = -1e9, double beta = 1e9) {
    if (depth == 0 || turns_left == 0) {
        if(player_turn == 0){
            return {evaluate_player(N, K, player_turn, board, aggressive, player_pos, player_stats, 
                enemy1_pos, enemy1_stats, 
                enemy2_pos, enemy2_stats), vector<string>{"O", "O", "O"}};
        } else {
            return {evaluate_enemy(N, K, player_turn, board, aggressive, player_pos, player_stats, 
                enemy1_pos, enemy1_stats, 
                enemy2_pos, enemy2_stats), vector<string>{"O", "O", "O"}};
        }
    }
    
    // Set up for the current player's turn
    Position current_pos;
    Stats current_stats;
    
    if (player_turn == 0) {  // Player's turn
        current_pos = player_pos;
        current_stats = player_stats;
    } else if (player_turn == 1) {  // Enemy1's turn
        current_pos = enemy1_pos;
        current_stats = enemy1_stats;
    } else {  // Enemy2's turn
        current_pos = enemy2_pos;
        current_stats = enemy2_stats;
    }
    
    vector<Position> possible_moves = get_moves(board, N, current_pos);
    if (possible_moves.empty()) {
        if(player_turn == 0){
            return {evaluate_player(N, K, player_turn, board, aggressive, player_pos, player_stats, 
                enemy1_pos, enemy1_stats, 
                enemy2_pos, enemy2_stats), vector<string>{"O", "O", "O"}};
        } else {
            return {evaluate_enemy(N, K, player_turn, board, aggressive, player_pos, player_stats, 
                enemy1_pos, enemy1_stats, 
                enemy2_pos, enemy2_stats), vector<string>{"O", "O", "O"}};
        }
    }
    
    // Move ordering - process most promising moves first
    vector<pair<Position, double>> scored_moves;
    for (const Position& move_pos : possible_moves) {
        double score = 0;
        int cell_idx = find_cell_index(board, move_pos);
        if (cell_idx != -1) {
            string content = board[cell_idx].content;
            if (content == "S") score += 100;
            else if (isdigit(content[0])) score += stoi(content) * 10;
        }
        
        // For enemies, inverse the score (we want to process worst moves for player first)
        if (player_turn != 0) score = -score;
        
        scored_moves.push_back({move_pos, score});
    }
    
    // Sort moves by score (best first)
    sort(scored_moves.begin(), scored_moves.end(), 
         [](const auto& a, const auto& b) { return a.second > b.second; });
    
    tuple<double, double, double> best_utility;
    vector<string> best_move{"O", "O", "O"};
    bool first_valid_move = true;

    for (const auto& [move_pos, score] : scored_moves) {
        string direction = get_direction(current_pos, move_pos);
        Board new_board = board;
        
        Position new_player_pos = player_pos;
        Stats new_player_stats = player_stats;
        Position new_enemy1_pos = enemy1_pos;
        Stats new_enemy1_stats = enemy1_stats;
        Position new_enemy2_pos = enemy2_pos;
        Stats new_enemy2_stats = enemy2_stats;
        
        // Apply move effects based on which player is moving
        if (player_turn == 0) {  // Player's turn
            new_player_pos = move_pos;
            
            // Handle cell content for player
            int cell_idx = find_cell_index(new_board, move_pos);
            if (cell_idx != -1) {
                string cell_content = new_board[cell_idx].content;
                if (cell_content == "S") {  // Shield
                    new_player_stats = {get<0>(new_player_stats), true, get<2>(new_player_stats)};
                    new_board.erase(new_board.begin() + cell_idx);
                } else if (cell_content == "D" && !get<1>(new_player_stats)) {  // Danger without shield
                    continue;  // Skip this move
                } else if (isdigit(cell_content[0])) {  // Gold
                    new_player_stats = {get<0>(new_player_stats) + stoi(cell_content), 
                                       get<1>(new_player_stats), 
                                       get<2>(new_player_stats)};
                    new_board.erase(new_board.begin() + cell_idx);
                }
            }
        } else if (player_turn == 1) {  // Enemy1's turn
            new_enemy1_pos = move_pos;
            
            // Handle cell content for enemy1
            int cell_idx = find_cell_index(new_board, move_pos);
            if (cell_idx != -1) {
                string cell_content = new_board[cell_idx].content;
                if (cell_content == "S") {  // Shield
                    new_enemy1_stats = {get<0>(new_enemy1_stats), 
                                       get<1>(new_enemy1_stats), 
                                       true};
                    new_board.erase(new_board.begin() + cell_idx);
                } else if (cell_content == "D" && !get<2>(new_enemy1_stats)) {  // Danger without shield
                    continue;  // Skip this move
                } else if (isdigit(cell_content[0])) {  // Gold
                    new_enemy1_stats = {get<0>(new_enemy1_stats), 
                                       get<1>(new_enemy1_stats) + stoi(cell_content), 
                                       get<2>(new_enemy1_stats)};
                    new_board.erase(new_board.begin() + cell_idx);
                }
            }
        } else {  // Enemy2's turn
            new_enemy2_pos = move_pos;
            
            // Handle cell content for enemy2
            int cell_idx = find_cell_index(new_board, move_pos);
            if (cell_idx != -1) {
                string cell_content = new_board[cell_idx].content;
                if (cell_content == "S") {  // Shield
                    new_enemy2_stats = {get<0>(new_enemy2_stats), 
                                       get<1>(new_enemy2_stats), 
                                       true};
                    new_board.erase(new_board.begin() + cell_idx);
                } else if (cell_content == "D" && !get<2>(new_enemy2_stats)) {  // Danger without shield
                    continue;  // Skip this move
                } else if (isdigit(cell_content[0])) {  // Gold
                    new_enemy2_stats = {get<0>(new_enemy2_stats), 
                                       get<1>(new_enemy2_stats) + stoi(cell_content), 
                                       get<2>(new_enemy2_stats)};
                    new_board.erase(new_board.begin() + cell_idx);
                }
            }
        }

        int next_player_turn = (player_turn + 1) % 3;
        int next_turns_left = (next_player_turn == 0) ? turns_left - 1 : turns_left;
        
        // Recursive call with current alpha-beta values
        auto [utility, moves_from_recursion] = pruning_maxn(N, K, next_turns_left, new_board, aggressive,
                                                  new_player_pos, new_player_stats,
                                                  new_enemy1_pos, new_enemy1_stats,
                                                  new_enemy2_pos, new_enemy2_stats,
                                                  next_player_turn, depth - 1, alpha, beta);
        
        // Update best utility based on player perspective
        if (player_turn == 0) {  // Player's turn - maximize player utility
            if (first_valid_move || get<0>(utility) > get<0>(best_utility)) {
                best_utility = utility;
                best_move = moves_from_recursion;
                best_move[player_turn] = direction;
                first_valid_move = false;
                
                // Update alpha - best for player
                alpha = max(alpha, get<0>(utility));
            }
            
            // Pruning check - if this branch is too good for player, enemies won't allow it
            if (get<0>(utility) >= beta) {
                break;  // Prune - enemies won't let player get here
            }
        } else {  // Enemy turns - minimize player utility
            if (first_valid_move || get<0>(utility) < get<0>(best_utility)) {
                best_utility = utility;
                best_move = moves_from_recursion;
                best_move[player_turn] = direction;
                first_valid_move = false;
                
                // Update beta - worst for player
                beta = min(beta, get<0>(utility));
            }
            
            // Pruning check - if this branch is too bad for player, player won't choose path leading here
            if (get<0>(utility) <= alpha) {
                break;  // Prune - player won't choose a path leading here
            }
        }
    }
    
    if (first_valid_move) {
        return {{0.0, 0.0, 0.0}, {"O", "O", "O"}};
    } else {
        return {best_utility, best_move};
    }
}

// Choose move function
tuple<string, vector<Position>> choose_move(int N, int K, Board board, 
                                   vector<int> player_state,
                                   vector<int> enemy1_state, 
                                   vector<int> enemy2_state) {
    // Gold, Shield, Rockets for player
    Position player_pos = {player_state[0], player_state[1], player_state[2]};
    Stats player_stats = {player_state[3], static_cast<bool>(player_state[4]), player_state[5]};

    // Alive or not, Gold, Shield for enemies
    Position enemy1_pos = {enemy1_state[0], enemy1_state[1], enemy1_state[2]};
    Stats enemy1_stats = {enemy1_state[3], enemy1_state[4], static_cast<bool>(enemy1_state[5])};

    Position enemy2_pos = {enemy2_state[0], enemy2_state[1], enemy2_state[2]};
    Stats enemy2_stats = {enemy2_state[3], enemy2_state[4], static_cast<bool>(enemy2_state[5])};

    string best_move;
    tuple<double, double, double> best_utilities;

    string best_enemy1_move;
    string best_enemy2_move;
    
    // Using vectors instead of maps for tracking utilities
    vector<pair<string, double>> enemy1_utilities;
    vector<pair<string, double>> enemy2_utilities;

    vector<Position> possible_moves = get_moves(board, N, player_pos);

    // Add current position to history (keep only last 20 positions)
    position_history.push_back(player_pos);
    if (position_history.size() >= 20) {
        position_history.erase(position_history.begin());
    }

    bool found_best_move = false;

    // Aggressive or Not
    // -1 for not aggressive, move away from enemies
    // 0 for neutral
    // 1 for aggressive, move towards enemies
    
    int aggressive = 0;
    if(K <= (int) TURNS * 0.2){
        if(get<0>(player_stats) > get<1>(enemy1_stats) && get<0>(player_stats) > get<1>(enemy2_stats)){
            aggressive = -1;
        } else {
            aggressive = 1;
        }
    }

    // Forced oscillation avoidance
    string override_direction;
    bool oscillation_override = detect_oscillation_and_choose_direction(
        board, player_pos, player_stats, 
        enemy1_pos, enemy1_stats, 
        enemy2_pos, enemy2_stats,
        aggressive, N, override_direction);

    if (oscillation_override) {
        // Skip normal move selection and use the override direction
        return {override_direction, {}};
    }

    for (const Position& move : possible_moves) {
        // Hard collision avoidance
        vector<Position> enemy1_possible_move = get_moves(board, N, enemy1_pos);
        vector<Position> enemy2_possible_move = get_moves(board, N, enemy2_pos);
        
        if (aggressive <= 0) {
            if (find(enemy1_possible_move.begin(), enemy1_possible_move.end(), move) != enemy1_possible_move.end() ||
                find(enemy2_possible_move.begin(), enemy2_possible_move.end(), move) != enemy2_possible_move.end()) {
                continue;
            }
        }

        if ((get<0>(enemy1_stats) == 1 && move == enemy1_pos) || 
            (get<0>(enemy2_stats) == 1 && move == enemy2_pos)) {
            continue; // Skip this move - would collide with an enemy
        }
        
        string direction = get_direction(player_pos, move);
        Board new_board = board;
        Stats new_player_stats = player_stats;
        Position new_player_pos = move;

        int cell_idx = find_cell_index(new_board, move);
        if (cell_idx != -1) {
            string cell_content = new_board[cell_idx].content;
            if (cell_content == "S") {
                new_player_stats = {get<0>(new_player_stats), true, get<2>(new_player_stats)};
                new_board.erase(new_board.begin() + cell_idx);
            } else if (cell_content == "D" && !get<1>(new_player_stats)) {
                continue;
            } else {
                if (cell_content == "D") {
                    // No benefit for walking over danger with shield
                } else if (isdigit(cell_content[0])) {
                    new_player_stats = {get<0>(new_player_stats) + stoi(cell_content), 
                                       get<1>(new_player_stats), 
                                       get<2>(new_player_stats)};
                }
                new_board.erase(new_board.begin() + cell_idx);
            }
        }

        vector<tuple<string, double>> move_utilities;
        // Run maxn algorithm to get utilities for all players
        // if(K <= TURNS * 0.1){
        if(K <= TURNS * 0.1){
            DEPTH = 4;
            auto [utilities, moves] = maxn(N, K, K-1, new_board, aggressive, 
                new_player_pos, new_player_stats,
                enemy1_pos, enemy1_stats,
                enemy2_pos, enemy2_stats,
                1, DEPTH);  // Start with enemy1 turn, depth = DEPTH

            
            move_utilities.push_back({direction, get<0>(utilities)});
            // Store utilities by enemy and move
            enemy1_utilities.emplace_back(moves[1], get<1>(utilities));
            enemy2_utilities.emplace_back(moves[2], get<2>(utilities));
            
            // First-time initialization or better move for current player
            if (!found_best_move || get<0>(utilities) > get<0>(best_utilities)) {
                best_utilities = utilities;
                best_move = direction;
                found_best_move = true;
            }
        } else {
            DEPTH = 5;
            auto [utilities, moves] = maxn(N, K, K-1, new_board, aggressive, 
                new_player_pos, new_player_stats,
                enemy1_pos, enemy1_stats,
                enemy2_pos, enemy2_stats,
                1, DEPTH);  // Start with enemy1 turn, depth = DEPTH
            
            move_utilities.push_back({direction, get<0>(utilities)});

            // Store utilities by enemy and move
            enemy1_utilities.emplace_back(moves[1], get<1>(utilities));
            enemy2_utilities.emplace_back(moves[2], get<2>(utilities));
            
            // First-time initialization or better move for current player
            if (!found_best_move || get<0>(utilities) > get<0>(best_utilities)) {
                best_utilities = utilities;
                best_move = direction;
                found_best_move = true;
            }
        }
        // ofstream dout("debug.txt", ios::app);
        // for (const auto& [dir, util] : move_utilities) {
        //     dout << "  " << dir << ": " << util << endl;
        // }
        // dout.close();
    }
    
    // ofstream dout("debug.txt", ios::app);
    // dout << "Aggressive: " << aggressive << endl;
    // dout.close();

    // Find the best predicted moves for enemies based on collected utilities
    double best_enemy1_utility = -1e9;
    double best_enemy2_utility = -1e9;
    
    for (const auto& [move, utility] : enemy1_utilities) {
        if (utility > best_enemy1_utility) {
            best_enemy1_utility = utility;
            best_enemy1_move = move;
        }
    }
    
    for (const auto& [move, utility] : enemy2_utilities) {
        if (utility > best_enemy2_utility) {
            best_enemy2_utility = utility;
            best_enemy2_move = move;
        }
    }
    
    // Default if no good move found
    if (!found_best_move && !possible_moves.empty()) {
        best_move = get_direction(player_pos, possible_moves[0]);
        return {best_move, {}};
    }
    
    // Determine the rocket destination
    Position future_enemy1_pos = (best_enemy1_move.empty()) ? 
                                enemy1_pos : apply_direction(enemy1_pos, best_enemy1_move);
    Position future_enemy2_pos = (best_enemy2_move.empty()) ? 
                                enemy2_pos : apply_direction(enemy2_pos, best_enemy2_move);
    
    
    vector<Position> rockets;
    // // Fire at the player camping the treasure
    // Position mid_pos = {0,0,0};
    // if(future_enemy1_pos == mid_pos && hex_distance(apply_direction(player_pos, best_move), future_enemy1_pos) <= 2){
    //     rockets.push_back(mid_pos);
    // }
    // if(future_enemy2_pos == mid_pos && hex_distance(apply_direction(player_pos, best_move), future_enemy2_pos) <= 2){
    //     rockets.push_back(mid_pos);
    // }
    // // Fire when there is not much turn left
    // if ((K <= 4) || (K <= 6 && get<2>(player_stats) >= 5)) {
    //     if(K == 1){ // last shot
    //         Position target;
    //         if(hex_distance(player_pos, future_enemy1_pos) < hex_distance(player_pos, future_enemy2_pos)){
    //             target = future_enemy1_pos;
    //             rockets.push_back(future_enemy1_pos);
    //         } else {
    //             target = future_enemy2_pos;
    //             rockets.push_back(future_enemy2_pos);
    //         }
    //     } else {
    //         if(aggressive >= 0){
    //             // Aggressive fire style
    //             if (best_enemy1_utility > best_enemy2_utility) {
    //                 rockets.push_back(future_enemy1_pos);
    //             } else if (best_enemy2_utility > best_enemy1_utility) {
    //                 rockets.push_back(future_enemy2_pos);
    //             } else {
    //                 rockets.push_back(future_enemy1_pos);
    //                 rockets.push_back(future_enemy2_pos);
    //             }
    //         } else {
    //             // Defensive fire style
    //             if(hex_distance(player_pos, enemy1_pos) > hex_distance(player_pos, enemy2_pos)){
    //                 rockets.push_back(future_enemy1_pos);
    //             } else if(hex_distance(player_pos, enemy1_pos) < hex_distance(player_pos, enemy2_pos)){
    //                 rockets.push_back(future_enemy2_pos);
    //             } else {
    //                 rockets.push_back(future_enemy1_pos);
    //                 rockets.push_back(future_enemy2_pos);
    //             }
    //         }
    //     }
        
    // }
    
    return {best_move, rockets};
}

// Main function
int main() {
    srand(static_cast<unsigned int>(time(nullptr)));

    ifstream fin("MAP.INP");
    if (!fin.is_open()) {
        return 1;
    }
    
    vector<string> tokens = read_tokens(fin);
    if (tokens.size() < 3) {
        return 1;
    }
    
    int N = stoi(tokens[0]);
    int K = stoi(tokens[1]);
    int P = stoi(tokens[2]);
    // In the main function, modify the TURNS initialization:
    if (P == 1) {  // During the move phase (not position selection)
        // Try to read the TURNS value from STATE.OUT if it exists
        ifstream state_in("STATE.OUT");
        if (state_in.is_open()) {
            state_in >> TURNS;
            state_in.close();
        } else if (TURNS == -1) {
            // First move (no state file yet) - initialize and save
            TURNS = K;
            ofstream state_out("STATE.OUT");
            state_out << TURNS;
            state_out.close();
        }
    }

    if (P == 0) {
        // Phase: choose starting position
        string team_line;
        getline(fin, team_line);
        if (team_line.empty()) {
            return 1;
        }
        int team = stoi(team_line);
        
        string C_line;
        getline(fin, C_line);
        int C = stoi(C_line);
        
        set<Position> non_empty;
        vector<pair<Position, string>> board_content;
        for (int i = 0; i < C; i++) {
            string line;
            getline(fin, line);
            istringstream iss(line);
            int q, r, s;
            string value;
            if (!(iss >> q >> r >> s >> value)) {
                continue;
            }
            non_empty.insert({q, r, s});
            board_content.emplace_back(Position{q, r, s}, value);
        }

        Position chosen = choose_shield_focused_starting_position(N, team, non_empty, board_content);
        // for (int i = 0; i < C; i++) {
        //     string line;
        //     getline(fin, line);
        //     istringstream iss(line);
        //     int q, r, s;
        //     string value;
        //     if (!(iss >> q >> r >> s >> value)) {
        //         continue;
        //     }
        //     // Value is not used for position selection
        //     non_empty.insert({q, r, s});
        // }
        // Position chosen = choose_random_starting_position(N, team, non_empty);
        
        ofstream fout("ACT.OUT");
        fout << get<0>(chosen) << " " << get<1>(chosen) << " " << get<2>(chosen) << endl;
        fout.close();
    } else {
        // Phase: move
        // The second line contains the current ship information
        vector<string> tokens_ship = read_tokens(fin);
        if (tokens_ship.size() < 6) {
            return 1;
        }
        
        vector<int> player_state;
        for (int i = 0; i < 6; i++) {
            player_state.push_back(stoi(tokens_ship[i]));
        }
        
        vector<vector<int>> enemy_states;
        for (int i = 0; i < 2; i++) {
            vector<string> tokens_enemy_ship = read_tokens(fin);
            if (tokens_enemy_ship.size() < 6) {
                return 1;
            }
            
            vector<int> enemy_state;
            for (const auto& token : tokens_enemy_ship) {
                enemy_state.push_back(stoi(token));
            }
            enemy_states.push_back(enemy_state);
        }
        
        string C_line;
        getline(fin, C_line);
        int C = stoi(C_line);
        
        Board board;
        for (int i = 0; i < C; i++) {
            string line;
            getline(fin, line);
            istringstream iss(line);
            int q, r, s;
            string value;
            if (!(iss >> q >> r >> s >> value)) {
                continue;
            }
            board.emplace_back(Position{q, r, s}, value);
        }
        
        // auto start_time = chrono::high_resolution_clock::now();
        auto [chosen, rockets] = choose_move(N, K, board, player_state, enemy_states[0], enemy_states[1]);
        // auto end_time = chrono::high_resolution_clock::now();
        // auto duration = chrono::duration_cast<chrono::milliseconds>(end_time - start_time).count();
        // ofstream dout("debug.txt", ios::app);
        // dout << K << " " << duration << endl;
        // dout.close();
        
        ofstream fout("ACT.OUT");
        fout << chosen << endl;
        fout << rockets.size() << endl;
        for (const auto& rocket_pos : rockets) {
            fout << get<0>(rocket_pos) << " " << get<1>(rocket_pos) << " " << get<2>(rocket_pos) << endl;
        }
        fout.close();
    }
    
    fin.close();
    return 0;
}

// What had been done:
// Max^n
// Colliding with other agents
// Add rockets bantumlum
// Oscillation Problem (maybe done)

// TODO:
// Rocket avoidance
// Pruning
// Evaluating function using enemy pos
// Finding optimal starting position

/*
g++ -Ofast -o examples/agents/tian/tian examples/agents/tian/tian.cpp
python main.py --map examples/maps/map.json --agents examples/agents/mybot/main examples/agents/mybot_1/main examples/agents/mybot_2/main --output data/logs/mybot_civil_war.json
python main.py --map examples/maps/map.json --agents examples/agents/tian/tian-ofast examples/agents/monte/monte examples/agents/bot9/main.py --output data/logs/tian_vs_monte_vs_bot9.json
*/
