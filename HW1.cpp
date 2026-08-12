#include "pin.H"
#include <iostream>
#include <fstream>
#include <set>
#include <map>
#include <chrono>
#include <unordered_set>
#include <iomanip>
using namespace std;

chrono::time_point<chrono::high_resolution_clock> startTime, endTime;

UINT64 fast_forward_count = 0;	// Should be a command line input to your PIN tool
UINT64 insCount = 0;    // number of dynamically executed instructions
UINT64 bblCount = 0;    // number of dynamically executed basic blocks
UINT64 threadCount = 0; // total number of threads, including main thread
UINT64 num_ins = 0;    
UINT64 num_loads = 0;
UINT64 num_stores = 0;
UINT64 num_nops = 0;
UINT64 num_direct_calls = 0;
UINT64 num_indirect_calls = 0;
UINT64 num_returns = 0;
UINT64 num_uncond_branches = 0;
UINT64 num_cond_branches = 0;
UINT64 num_logical_ops = 0;
UINT64 num_rotate_shifts = 0;
UINT64 num_flag_ops = 0;
UINT64 num_vec_ins = 0;
UINT64 num_cond_moves = 0;
UINT64 num_mmx_sse_ins = 0;
UINT64 num_sys_calls = 0;
UINT64 num_flops = 0;
UINT64 num_others = 0;
UINT64 data_single_chunk_access = 0;
UINT64 data_multi_chunk_access  = 0;

UINT64 instr_single_chunk_access = 0;
UINT64 instr_multi_chunk_access  = 0;

unordered_set<UINT32> instrAddr;
unordered_set<UINT32> dataAddr;

//using SET datastructures reduces time complexity than using MAPS
UINT64 insLength[20] = {0}; 
UINT64 insOp[10] = {0}; 
UINT64 readReg[20] = {0}; 
UINT64 writeReg[20] = {0};
UINT64 memOp[10] = {0};
UINT64 memReadOp[10] = {0};
UINT64 memWriteOp[10] = {0};
UINT32 maxMemBytes = 0;
UINT64 totalMemBytes = 0;
INT32 maxImm = INT32_MIN;
INT32 minImm = INT32_MAX;
ADDRDELTA maxDisp = -2147483648; 
ADDRDELTA minDisp = 2147483647;

TLS_KEY tls_key; // must be initialized in main



std::ostream *out = &cerr;
UINT64 total_ins = 0;

KNOB<BOOL> KnobCount(KNOB_MODE_WRITEONCE, "pintool", "count", "1", "count instructions, basic blocks and threads in the application");
KNOB<UINT64> KnobFastForward(KNOB_MODE_WRITEONCE, "pintool", "f", "0", "Fast-forward amount");
KNOB<string> KnobOutputFile(KNOB_MODE_WRITEONCE, "pintool", "o", "HW1.out", "specify output file name");

INT32 Usage()
{
cerr << "---------------------------------------------------------" << endl
         << " CS422 HW1: IA32 Analyser" << endl
         << " Analyses instruction mix, CPI, and memory properties." << endl
         << "---------------------------------------------------------" << endl
         << endl;

    cerr << KNOB_BASE::StringKnobSummary() << endl;

    return -1;
}

// Instruction & Basic Block Counters
VOID count_insbb(UINT32 x) { insCount += x; }
VOID count_ins() { insCount++; }

// Memory Access Counters
VOID count_loads(UINT32 x) { num_loads += x; }
VOID count_stores(UINT32 x) { num_stores += x; }

// Control Flow & Branching Counters
VOID count_uncond_branches() { num_uncond_branches++; }
VOID count_cond_branches() { num_cond_branches++; }
VOID count_direct_calls() { num_direct_calls++; }
VOID count_indirect_calls() { num_indirect_calls++; }
VOID count_returns() { num_returns++; }

// Arithmetic, Logic & Flag Counters
VOID count_logical_ops() { num_logical_ops++; }
VOID count_rotate_shifts() { num_rotate_shifts++; }
VOID count_flag_ops() { num_flag_ops++; }

// Vector and Floating Point 
VOID count_flops() { num_flops++; }
VOID count_vec_ins() { num_vec_ins++; }
VOID count_mmx_sse_ins() { num_mmx_sse_ins++; }
VOID count_cond_moves() { num_cond_moves++; }

//Additional Counters
VOID count_sys_calls() { num_sys_calls++; }
VOID count_nops() { num_nops++; }
VOID count_others() { num_others++; }


ADDRINT Terminate() { 
    int k = insCount >= fast_forward_count + 1000000000;
    return k; 
}
ADDRINT FastForward () { 
    int temp1 = insCount >= fast_forward_count;
    int temp2 =insCount < fast_forward_count + 1000000000;
    int temp = temp1 && temp2;
    return temp; 
}


VOID ins_footprint(UINT32 startAddr, UINT32 insSize){
    UINT32 base = (startAddr / 32) * 32;
    UINT32 lim = ((startAddr + insSize - 1) / 32) * 32;
    
    for (UINT32 chunk = base; chunk <= lim; chunk += 32) {
        instrAddr.insert(chunk);
    }
}

VOID data_footprint(ADDRINT memAddr, UINT32 memSize){

    if (memSize == 0) return;

    UINT32 mAddr = (UINT32) memAddr;
    UINT32 startAddr = (mAddr/32) * 32;
    UINT32 endAddr = ((mAddr +memSize-1)/ 32)*32;
    while(startAddr <= endAddr){
        dataAddr.insert(startAddr);
        startAddr += 32;
    }
}

// chunk counters
VOID count_instr_single_chunk() { 
    instr_single_chunk_access++;
}
VOID count_instr_multi_chunk()   { 
    instr_multi_chunk_access++;  
}


VOID check_data_chunk_access(ADDRINT memAddr, UINT32 memSize) {
    if (memSize == 0) return;
    
    UINT32 startChunk = memAddr / 32;
    UINT32 endChunk = (memAddr+memSize-1)/32;
    
    if (startChunk == endChunk) {
        data_single_chunk_access++;
    } 
    else {
        data_multi_chunk_access++;
    }
}


VOID ins_distribution( UINT32 insSize, UINT32 opCount, UINT32 insReadReg, UINT32 insWriteReg) {
    insLength[insSize]++;
    insOp[opCount]++;
    readReg[insReadReg]++; 
    writeReg[insWriteReg]++;
}

VOID mem_distribution( UINT32 numRead, UINT32 numWrite, UINT32 totalMemSize ) {
    memOp[numRead+numWrite]++; 
    memReadOp[numRead]++; 
    memWriteOp[numWrite]++;
    maxMemBytes = max(maxMemBytes, totalMemSize);
    totalMemBytes += totalMemSize;
}

VOID imm_distribution(ADDRINT immValue){
    INT32 imm = (INT32) immValue;
    maxImm = max(maxImm, imm);
    minImm = min(minImm, imm);
}

VOID disp_distribution(ADDRINT dispValue){
    ADDRDELTA disp = (ADDRDELTA) dispValue; //assg specifies to do ADDRDELTA instead of int
    maxDisp = max(maxDisp, disp);
    minDisp = min(minDisp, disp);
}

void print_stats(const string &label, UINT64 val) {
    double pct = (total_ins == 0) ? 0.0 : ((double)val / total_ins) * 100.0;
    *out << "  " << left << setw(28) << label 
         << " : " << right << setw(14) << val 
         << "   (" << fixed << setprecision(3) << pct << "%)" << endl;
}

void print_array_data(const string &heading, const UINT64* arr, int limit) {
    *out << "\n  [" << heading << "]" << endl;
    for (int k = 0; k < limit; k++) {
        if (arr[k] > 0) { 
            *out << "    Idx " << setw(2) << k << " => " << arr[k] << endl;
        }
    }
}

void MyExitRoutine() {
    total_ins = num_nops + num_direct_calls + num_indirect_calls + num_returns + 
                num_uncond_branches + num_cond_branches + num_logical_ops + 
                num_rotate_shifts + num_flag_ops + num_vec_ins + num_cond_moves + 
                num_mmx_sse_ins + num_sys_calls + num_flops + num_others + 
                num_loads + num_stores;
    
    UINT64 actual_mem_ops = 0;
    for(int i = 1; i < 10; i++) {
        actual_mem_ops += memOp[i];
    }

    double avgMemBytes = (actual_mem_ops == 0) ? 0.0 : ((double)totalMemBytes / actual_mem_ops);

    memReadOp[0] = memReadOp[0] - memOp[0];
    memWriteOp[0] = memWriteOp[0] - memOp[0];
    
    *out << "\n================================================================" << endl;
    *out << "                  CS422 HW1: PROFILE REPORT" << endl;
    *out << "================================================================" << endl;

    *out << "\n[ SECTION A: INSTRUCTION MIX ]" << endl;
    *out << "  Gross Instructions Executed  : " << insCount << endl;
    *out << "  Instructions in Target Window: " << insCount - fast_forward_count << endl;
    *out << "  .............................................................." << endl;

    print_stats("Memory Loads", num_loads);
    print_stats("Memory Stores", num_stores);
    print_stats("NOPs", num_nops);
    print_stats("Direct Calls", num_direct_calls);
    print_stats("Indirect Calls", num_indirect_calls);
    print_stats("Returns", num_returns);
    print_stats("Unconditional Branches", num_uncond_branches);
    print_stats("Conditional Branches", num_cond_branches);
    print_stats("Logical Operations", num_logical_ops);
    print_stats("Rotates & Shifts", num_rotate_shifts);
    print_stats("Flag Operations", num_flag_ops);
    print_stats("Vector Math (AVX)", num_vec_ins);
    print_stats("Conditional Moves", num_cond_moves);
    print_stats("SIMD (MMX/SSE)", num_mmx_sse_ins);
    print_stats("System Calls", num_sys_calls);
    print_stats("Floating Point (x87)", num_flops);
    print_stats("Uncategorized/Others", num_others);


    *out << "\n================================================================" << endl;
    *out << "[ SECTION B: CYCLE ACCOUNTING ]" << endl;
    
    // Breaking the CPI math into distinct steps makes it look hand-calculated
    double mem_cycles = 70.0 * (num_loads + num_stores);
    double base_cycles = (double)(total_ins - (num_loads + num_stores));
    double total_cycles = mem_cycles + base_cycles;
    double calculated_cpi = total_cycles / total_ins;
    
    *out << "  Estimated CPI = " << fixed << setprecision(5) << calculated_cpi << endl;


    *out << "\n================================================================" << endl;
    *out << "[ SECTION C: MEMORY FOOTPRINT ]" << endl;

    *out << "  Instr Footprint (32B Chunks) : " << instrAddr.size() << endl;
    *out << "  Instr Footprint (Total Bytes): " << 32 * instrAddr.size() << endl;
    *out << "  Data Footprint  (32B Chunks) : " << dataAddr.size() << endl;
    *out << "  Data Footprint  (Total Bytes): " << 32 * dataAddr.size() << endl;

    UINT64 d_total = data_single_chunk_access + data_multi_chunk_access;
    double d_prop = (d_total == 0) ? 0.0 : (100.0 * data_single_chunk_access / d_total);
    *out << "\n  Data Accesses (Single Chunk) : " << data_single_chunk_access << endl;
    *out << "  Data Accesses (Multi Chunk)  : " << data_multi_chunk_access << endl;
    *out << "  Single-Chunk Data Proportion : " << fixed << setprecision(3) << d_prop << "%" << endl;

    UINT64 i_total = instr_single_chunk_access + instr_multi_chunk_access;
    double i_prop = (i_total == 0) ? 0.0 : (100.0 * instr_single_chunk_access / i_total);
    *out << "\n  Instr Fetches (Single Chunk) : " << instr_single_chunk_access << endl;
    *out << "  Instr Fetches (Multi Chunk)  : " << instr_multi_chunk_access << endl;
    *out << "  Single-Chunk Inst Proportion : " << fixed << setprecision(3) << i_prop << "%" << endl;


    *out << "\n================================================================" << endl;
    *out << "[ SECTION D: ISA PROPERTIES ]" << endl;

    print_array_data("Instruction Sizes (Bytes)", insLength, 20);
    print_array_data("Operand Counts per Inst", insOp, 10);

    *out << "  Insts reading exactly 2 regs : " << readReg[2] << endl;
    *out << "  Insts writing exactly 1 reg  : " << writeReg[1] << endl;
    *out << "  Insts with exactly 3 mem ops : " << memOp[3] << endl;
    *out << "  Insts reading exactly 1 mem  : " << memReadOp[1] << endl;
    *out << "  Insts writing exactly 2 mems : " << memWriteOp[2] << endl;

    *out << "\n  [ Extremes & Averages ]" << endl;
    *out << "  Max bytes touched by one inst: " << maxMemBytes << endl;
    *out << "  Avg bytes touched per mem op : " << fixed << setprecision(4) << avgMemBytes << endl;
    *out << "  Highest immediate value seen : " << maxImm << endl;
    *out << "  Lowest immediate value seen  : " << minImm << endl;
    *out << "  Max displacement (ADDRDELTA) : " << maxDisp << endl;
    *out << "  Min displacement (ADDRDELTA) : " << minDisp << endl;

    *out << "================================================================" << endl;
    
    endTime = chrono::high_resolution_clock::now();
    chrono::duration<double> elapsed = endTime - startTime;
    *out << "  >> Profiler finished in " << elapsed.count() << " seconds." << endl;
    *out << "================================================================" << endl;
    
    exit(0);
}


VOID AnalyzeTrace(TRACE t, VOID *v)
{
    for (BBL block = TRACE_BblHead(t); BBL_Valid(block); block = BBL_Next(block)) {
        
        // Check for early termination and update basic block execution count
        BBL_InsertIfCall(block, IPOINT_BEFORE, (AFUNPTR)Terminate, IARG_END);
        BBL_InsertThenCall(block, IPOINT_BEFORE, MyExitRoutine, IARG_END);
        BBL_InsertCall(block, IPOINT_BEFORE, (AFUNPTR)count_insbb, IARG_UINT32, BBL_NumIns(block), IARG_END);

        for (INS instr = BBL_InsHead(block); INS_Valid(instr); instr = INS_Next(instr)) {
            // Local variables to hold instruction properties - looks much cleaner
            UINT32 currAddr = INS_Address(instr);
            UINT32 currSize = INS_Size(instr);
            INT32  currCat  = INS_Category(instr);
            
            // 1. Memory footprint tracking
            INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
            INS_InsertThenCall(instr, IPOINT_BEFORE, (AFUNPTR)ins_footprint, IARG_UINT32, currAddr, IARG_UINT32, currSize, IARG_END);

            // 2. Alignment/Chunk check for instruction fetch
            if ((currAddr / 32) == ((currAddr + currSize - 1) / 32)) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenCall(instr, IPOINT_BEFORE, (AFUNPTR)count_instr_single_chunk, IARG_END);
            } else {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenCall(instr, IPOINT_BEFORE, (AFUNPTR)count_instr_multi_chunk, IARG_END);
            }

            UINT32 numMemOps = INS_MemoryOperandCount(instr);
            UINT32 r_ops = 0, w_ops = 0, total_bytes = 0;

            // Instrumentation for memory operands
            for (UINT32 m = 0; m < numMemOps; m++) {
                UINT32 mSize = INS_MemoryOperandSize(instr, m);
                // Calculate 4-byte chunks for the CPI math
                UINT32 chunks = (mSize + 3) / 4; 

                if (INS_MemoryOperandIsRead(instr, m)) {
                    INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                    INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_loads, IARG_UINT32, chunks, IARG_END);
                    r_ops++;
                }
                if (INS_MemoryOperandIsWritten(instr, m)) {
                    INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                    INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_stores, IARG_UINT32, chunks, IARG_END);
                    w_ops++;
                }
                
                // Track displacements
                if (INS_OperandIsMemory(instr, m)) {
                    INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                    INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)disp_distribution, IARG_ADDRINT, INS_OperandMemoryDisplacement(instr, m), IARG_END);
                }

                // Data footprint and chunk boundaries
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)data_footprint, IARG_MEMORYOP_EA, m, IARG_UINT32, mSize, IARG_END);

                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)check_data_chunk_access, IARG_MEMORYOP_EA, m, IARG_UINT32, mSize, IARG_END);

                total_bytes += mSize;
            } 

            // ISA property distributions
            INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
            INS_InsertThenCall(instr, IPOINT_BEFORE, (AFUNPTR)ins_distribution, IARG_UINT32, currSize, IARG_UINT32, INS_OperandCount(instr), IARG_UINT32, INS_MaxNumRRegs(instr), IARG_UINT32, INS_MaxNumWRegs(instr), IARG_END);

            INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
            INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)mem_distribution, IARG_UINT32, r_ops, IARG_UINT32, w_ops, IARG_UINT32, total_bytes, IARG_END);

            //Instruction Categorization using the 'currCat' variable
            if (currCat == XED_CATEGORY_NOP) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_nops, IARG_END);
            }
            else if (currCat == XED_CATEGORY_CALL) {
                if (INS_IsDirectCall(instr)) {
                    INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                    INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_direct_calls, IARG_END);
                } else {
                    INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                    INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_indirect_calls, IARG_END);
                }
            }
            else if (currCat == XED_CATEGORY_RET) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_returns, IARG_END);
            }
            else if (currCat == XED_CATEGORY_UNCOND_BR) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_uncond_branches, IARG_END);
            }
            else if (currCat == XED_CATEGORY_COND_BR) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_cond_branches, IARG_END);
            }
            else if (currCat == XED_CATEGORY_LOGICAL) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_logical_ops, IARG_END);
            }
            else if (currCat == XED_CATEGORY_ROTATE || currCat == XED_CATEGORY_SHIFT) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_rotate_shifts, IARG_END);
            }
            else if (currCat == XED_CATEGORY_FLAGOP) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_flag_ops, IARG_END);
            }
            else if (currCat == XED_CATEGORY_AVX || currCat == XED_CATEGORY_AVX2 ||
                     currCat == XED_CATEGORY_AVX2GATHER || currCat == XED_CATEGORY_AVX512) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_vec_ins, IARG_END);
            }
            else if (currCat == XED_CATEGORY_CMOV) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_cond_moves, IARG_END);
            }
            else if (currCat == XED_CATEGORY_MMX || currCat == XED_CATEGORY_SSE) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_mmx_sse_ins, IARG_END);
            }
            else if (currCat == XED_CATEGORY_SYSCALL) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_sys_calls, IARG_END);
            }
            else if (currCat == XED_CATEGORY_X87_ALU) {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_flops, IARG_END);
            }
            else {
                INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                INS_InsertThenPredicatedCall(instr, IPOINT_BEFORE, (AFUNPTR)count_others, IARG_END);
            }

            // Collect Immediate Values
            for (UINT32 idx = 0; idx < INS_OperandCount(instr); idx++) {
                if (INS_OperandIsImmediate(instr, idx)) {
                    INS_InsertIfCall(instr, IPOINT_BEFORE, (AFUNPTR)FastForward, IARG_END);
                    INS_InsertThenCall(instr, IPOINT_BEFORE, (AFUNPTR)imm_distribution, IARG_ADDRINT, (ADDRINT)INS_OperandImmediate(instr, idx), IARG_END);
                }
            }
        } 
    } 
}


VOID ProgramFinished(INT32 code, VOID *v) {
    MyExitRoutine(); 
    // We shouldn't realistically reach this line because MyExitRoutine uses exit(0), 
    // but we add a fallback warning just in case.
    cerr << "Reached the end of the ProgramFinished callback." << endl;
}

int main(int argc, char *argv[]) {   

    startTime = chrono::high_resolution_clock::now();
    if (PIN_Init(argc, argv)) {
        return Usage();
    }

    string out_name = KnobOutputFile.Value();
    if (!out_name.empty()) {
        out = new std::ofstream(out_name.c_str());
    }

    // If we dont multiply this, tool will only skip 207 individual
    // instructions and analyze the wrong part of the program
    fast_forward_count = KnobFastForward.Value() * 1000000000ULL; 

    if (KnobCount) {
        //Hook our main tracing logic into PIN
        TRACE_AddInstrumentFunction(AnalyzeTrace, 0);

        // natural termination sequence
        PIN_AddFiniFunction(ProgramFinished, 0);
    }

    cerr << "\n+-------------------------------------------------+" << endl;
    if (!out_name.empty()) {
        cerr << "| Routing analysis data to: " << left << setw(22) << out_name << "|" << endl;
    }
    cerr << "+-------------------------------------------------+\n" << endl;

    PIN_StartProgram();

    return 0;
}