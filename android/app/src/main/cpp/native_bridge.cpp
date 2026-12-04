#include <jni.h>
#include "chess_coach/api.h"

namespace {
jstring take(JNIEnv* env, const char* value) {
    jstring result = env->NewStringUTF(value == nullptr ? "{\"ok\":false,\"error\":\"native failure\"}" : value);
    cc_free_string(value);
    return result;
}
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_chesscoach_android_core_NativeCoach_analyzePosition(JNIEnv* env, jobject, jstring fen) {
    const char* chars = env->GetStringUTFChars(fen, nullptr);
    const char* response = cc_analyze_position_json(chars);
    env->ReleaseStringUTFChars(fen, chars);
    return take(env, response);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_chesscoach_android_core_NativeCoach_legalMoves(JNIEnv* env, jobject, jstring fen) {
    const char* chars = env->GetStringUTFChars(fen, nullptr);
    const char* response = cc_legal_moves_json(chars);
    env->ReleaseStringUTFChars(fen, chars);
    return take(env, response);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_chesscoach_android_core_NativeCoach_computerMove(JNIEnv* env, jobject, jstring fen, jint depth) {
    const char* chars=env->GetStringUTFChars(fen,nullptr);const char* response=cc_computer_move_json(chars,depth);
    env->ReleaseStringUTFChars(fen,chars);return take(env,response);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_chesscoach_android_core_NativeCoach_validateMove(JNIEnv* env, jobject, jstring fen, jstring uci) {
    const char* fenChars = env->GetStringUTFChars(fen, nullptr);
    const char* moveChars = env->GetStringUTFChars(uci, nullptr);
    const char* response = cc_validate_move_json(fenChars, moveChars);
    env->ReleaseStringUTFChars(fen, fenChars);
    env->ReleaseStringUTFChars(uci, moveChars);
    return take(env, response);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_chesscoach_android_core_NativeCoach_perft(JNIEnv* env, jobject, jstring fen, jint depth) {
    const char* chars = env->GetStringUTFChars(fen, nullptr);
    const char* response = cc_perft_json(chars, depth);
    env->ReleaseStringUTFChars(fen, chars);
    return take(env, response);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_chesscoach_android_core_NativeCoach_parsePgn(JNIEnv* env, jobject, jstring pgn) {
    const char* chars = env->GetStringUTFChars(pgn, nullptr);
    const char* response = cc_parse_pgn_json(chars);
    env->ReleaseStringUTFChars(pgn, chars);
    return take(env, response);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_chesscoach_android_core_NativeCoach_evaluateTrainingAttempt(JNIEnv* env, jobject, jstring content, jstring player, jstring client, jlong started, jlong completed, jint hints, jstring moves) {
    const char* a=env->GetStringUTFChars(content,nullptr);const char* b=env->GetStringUTFChars(player,nullptr);const char* c=env->GetStringUTFChars(client,nullptr);const char* d=env->GetStringUTFChars(moves,nullptr);
    const char* response=cc_evaluate_training_attempt_json(a,b,c,started,completed,hints,d);
    env->ReleaseStringUTFChars(content,a);env->ReleaseStringUTFChars(player,b);env->ReleaseStringUTFChars(client,c);env->ReleaseStringUTFChars(moves,d);return take(env,response);
}
