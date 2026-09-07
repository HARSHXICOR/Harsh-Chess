#include "chess_coach/chess_core.h"
#include "chess_coach/api.h"
#include "chess_coach/training/training_content.h"
#include "chess_coach/game.h"

#include <cassert>
#include <iostream>
#include <string>

using namespace chess_coach;

namespace {

Position position(std::string_view fen) {
    std::string error;
    auto parsed = Position::from_fen(std::string(fen), &error);
    if (!parsed) std::cerr << "FEN failed: " << error << '\n';
    assert(parsed);
    return *parsed;
}

Move uci(std::string_view value) {
    auto parsed = Position::move_from_uci(std::string(value));
    assert(parsed);
    return *parsed;
}

void play_uci(Position& current, std::string_view value) {
    std::string error;
    assert(current.apply(uci(value), &error));
}

void test_fen_and_legal_moves() {
    Position start = Position::initial();
    assert(start.to_fen() == "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    assert(start.legal_moves().size() == 20);
    play_uci(start, "e2e4");
    assert(start.to_fen() == "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1");

    std::string error;
    assert(!Position::from_fen("8/8/8/8/8/8/8/8 w - - 0 1", &error));
    assert(!error.empty());
}

void test_perft_reference_positions() {
    const Position start = Position::initial();
    assert(start.perft(0) == 1);
    assert(start.perft(1) == 20);
    assert(start.perft(2) == 400);
    assert(start.perft(3) == 8902);
    assert(start.perft(4) == 197281);

    const Position kiwipete = position("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    assert(kiwipete.perft(1) == 48);
    assert(kiwipete.perft(2) == 2039);
    assert(kiwipete.perft(3) == 97862);

    const Position endgame = position("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
    assert(endgame.perft(1) == 14);
    assert(endgame.perft(2) == 191);
    assert(endgame.perft(3) == 2812);
}

void test_special_moves() {
    Position castling = position("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    assert(castling.san_for(uci("e1g1")) == "O-O");
    play_uci(castling, "e1g1");
    assert((castling.at(Position::square_from_name("f1")) == Piece{PieceType::Rook, Color::White}));

    Position attacked_castle = position("r3k2r/8/8/8/2b5/8/8/R3K2R w KQkq - 0 1");
    assert(attacked_castle.san_for(uci("e1g1")).empty());

    Position en_passant = position("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
    assert(en_passant.san_for(uci("e5d6")) == "exd6");
    play_uci(en_passant, "e5d6");
    assert(en_passant.at(Position::square_from_name("d5")).type == PieceType::None);

    Position pinned_en_passant = position("k3r3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
    assert(pinned_en_passant.san_for(uci("e5d6")).empty());

    Position promotion = position("7k/P7/8/8/8/8/8/7K w - - 0 1");
    assert(promotion.san_for(uci("a7a8q")) == "a8=Q+");
    play_uci(promotion, "a7a8n");
    assert(promotion.at(Position::square_from_name("a8")).type == PieceType::Knight);
}

void test_terminal_and_draw_states() {
    assert(position("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1").status() == GameStatus::Stalemate);
    assert(position("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1").status() == GameStatus::Checkmate);
    assert(position("8/8/8/8/8/8/2B5/K6k w - - 0 1").status() == GameStatus::DrawInsufficientMaterial);
    assert(position("8/8/8/8/8/8/2R5/K6k w - - 100 1").status() == GameStatus::DrawFiftyMove);

    Position repetition = Position::initial();
    for (int cycle = 0; cycle < 2; ++cycle) {
        play_uci(repetition, "g1f3");
        play_uci(repetition, "g8f6");
        play_uci(repetition, "f3g1");
        play_uci(repetition, "f6g8");
    }
    assert(repetition.status() == GameStatus::DrawThreefoldRepetition);
}

void test_san_and_game_representation() {
    Position start = Position::initial();
    assert(start.san_for(uci("e2e4")) == "e4");
    assert(start.san_for(uci("g1f3")) == "Nf3");
    assert(start.move_from_san("Nf3") == uci("g1f3"));

    const std::string pgn =
        "[Event \"Core test\"]\n"
        "[Site \"Local\"]\n"
        "[Date \"2026.08.29\"]\n"
        "[Round \"1\"]\n"
        "[White \"Player\"]\n"
        "[Black \"Coach\"]\n"
        "[Result \"*\"]\n\n"
        "1. e4 {King pawn} e5 2. Nf3 (2. Bc4) Nc6 $1 3. Bb5 a6 *";
    std::string error;
    auto game = Game::from_pgn(pgn, &error);
    if (!game) std::cerr << "PGN failed: " << error << '\n';
    assert(game);
    assert(game->moves().size() == 6);
    assert(game->positions().size() == 7);
    assert(game->moves()[4].san == "Bb5");
    assert(game->metadata().event == "Core test");

    auto reparsed = Game::from_pgn(game->to_pgn(), &error);
    assert(reparsed);
    assert(reparsed->moves().size() == game->moves().size());
    assert(reparsed->current_position().to_fen() == game->current_position().to_fen());

    auto black_start = Game::from_pgn(
        "[SetUp \"1\"]\n[FEN \"4k3/8/8/8/8/8/8/4K3 b - - 0 23\"]\n[Result \"*\"]\n\n23... Kf7 *",
        &error);
    assert(black_start);
    assert(black_start->moves().size() == 1);
    assert(black_start->to_pgn().find("23... Kf7") != std::string::npos);

    Game fools_mate;
    assert(fools_mate.play_san("f3"));
    assert(fools_mate.play_san("e5"));
    assert(fools_mate.play_san("g4"));
    assert(fools_mate.play_san("Qh4#"));
    assert(fools_mate.current_position().status() == GameStatus::Checkmate);
    assert(fools_mate.metadata().result == "0-1");
}

void test_c_api() {
    assert(std::string(cc_core_version()) == "0.10.0");
    const char* perft = cc_perft_json("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 2);
    assert(std::string(perft).find("\"nodes\":400") != std::string::npos);
    cc_free_string(perft);
    const char* computer=cc_computer_move_json("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",2);
    assert(std::string(computer).find("\"ok\":true")!=std::string::npos);
    assert(std::string(computer).find("\"san\":")!=std::string::npos);
    cc_free_string(computer);
    const char* game = cc_parse_pgn_json("[Result \"*\"]\n\n1. e4 e5 *");
    assert(std::string(game).find("\"san\":\"e4\"") != std::string::npos);
    cc_free_string(game);
    chess_coach::training::TrainingContent content;
    content.fen="4k3/8/8/8/8/8/5n2/3QK3 w - - 0 1";
    content.skill=chess_coach::player::SkillId::ThreatRecognition;
    content.task_type=chess_coach::training::TrainingTaskType::IdentifyThreat;
    content.difficulty=chess_coach::training::TrainingDifficulty::Foundation;
    content.solution_moves={"d1a4"};content.acceptable_moves={"d1a4"};
    content.explanation_reference="test://threat";
    content.source={chess_coach::training::TrainingContentSourceKind::Bundled,"core-test","1.0"};
    content.content_id=chess_coach::training::stable_training_content_id(content);
    const std::string encoded=chess_coach::training::serialize(content);
    const char* training=cc_evaluate_training_attempt_json(encoded.c_str(),"player","client",1000,2000,0,"d1a4");
    const std::string training_json(training);
    assert(training_json.find("\"ok\":true")!=std::string::npos);
    assert(training_json.find("\"evidence\":\"TLE1|")!=std::string::npos);
    cc_free_string(training);
}

} // namespace

int main() {
    test_fen_and_legal_moves();
    test_perft_reference_positions();
    test_special_moves();
    test_terminal_and_draw_states();
    test_san_and_game_representation();
    test_c_api();
    std::cout << "all ChessCore tests passed\n";
}
