#include "ldpc_oms_layered_z32_wide_reference.hpp"
#include "ccsds_z32_test_encoder.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>

using namespace ldpc_z32_wide_ref;
using ccsds_z32_test::Codeword;

static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
static unsigned errors(const AppFrame& app, const Codeword& tx) {
    unsigned n=0;
    for (unsigned v=0; v<N; ++v) n += ((app[v]<0) != (tx[v]!=0));
    return n;
}
static int64_t state_peak(const Stats& s) {
    return std::max(s.max_abs_app,s.max_abs_r);
}
static int64_t arithmetic_peak(const Stats& s) {
    return std::max({state_peak(s),s.max_abs_q,s.max_abs_updated,
                     s.max_abs_delta,s.max_abs_sub_then_add});
}
static void merge(Stats& a, const Stats& b) {
    a.max_abs_app=std::max(a.max_abs_app,b.max_abs_app);
    a.max_abs_q=std::max(a.max_abs_q,b.max_abs_q);
    a.max_abs_r=std::max(a.max_abs_r,b.max_abs_r);
    a.max_abs_updated=std::max(a.max_abs_updated,b.max_abs_updated);
    a.max_abs_delta=std::max(a.max_abs_delta,b.max_abs_delta);
    a.max_abs_sub_then_add=std::max(a.max_abs_sub_then_add,b.max_abs_sub_then_add);
}

int main(int argc, char** argv) try {
    require(argc<=2,"Usage: test [output-directory]");
    const std::filesystem::path out=argc==2?argv[1]:"results/z32_fixed6";
    std::filesystem::create_directories(out);
    std::ofstream summary(out/"summary.csv"), frames(out/"frames.csv"),
        input(out/"input_frame_major.txt"), golden(out/"expected_app_i64.txt"),
        hard(out/"expected_hard_bits.txt"), transmitted(out/"transmitted_bits.txt"),
        manifest(out/"manifest.txt");
    for (auto* f : {&summary,&frames,&input,&golden,&hard,&transmitted,&manifest}) {
        require(bool(*f),"Cannot open output file");
        f->exceptions(std::ios::badbit|std::ios::failbit);
    }
    constexpr unsigned Sweeps=6, Count=256, Seed=20261111;
    // Structural checks run even with -DNDEBUG.
    require(params::rowPtr[0]==0 && params::rowPtr[C]==E,"rowPtr bounds");
    for (unsigned c=0;c<C;++c) {
        require(params::rowPtr[c+1]-params::rowPtr[c]==Degree,"check degree");
        for(unsigned e=params::rowPtr[c];e<params::rowPtr[c+1];++e) {
            require(params::rowVar[e]<N,"variable index");
            if(e>params::rowPtr[c]) require(params::rowVar[e-1]<params::rowVar[e],"sorted unique edges");
        }
    }
    InputFrame x{};x[0]=5000;x[1]=-5000;
    auto y=decode(x,0);
    require(y[0]==5000 && y[1]==-5000,"zero-sweep identity");
    bool rejected=false;try { (void)decode(x,7); } catch(const std::invalid_argument&) { rejected=true; }
    require(rejected,"sweep bound");
    x.fill(24);const auto zero=decode(x,Sweeps);
    require(std::all_of(zero.begin(),zero.end(),[](auto v){return v>0;}),"zero codeword");
    require(syndrome_ok(zero),"zero syndrome");
    ccsds_z32_test::Info u{};
    for(unsigned i=0;i<128;++i) u[i]=((i*17U+i/3U+5U)%11U)<5U;
    const auto tx=ccsds_z32_test::encode(u);
    require(std::any_of(tx.begin(),tx.end(),[](auto b){return b!=0;}),"nonzero fixture");
    for(unsigned v=0;v<N;++v)x[v]=tx[v]?-24:24;
    y=decode(x,Sweeps);
    require(errors(y,tx)==0,"nonzero clean codeword");
    for(unsigned v=0;v<N;++v)require(y[v]==(tx[v]?-zero[v]:zero[v]),"clean symmetry");
    unsigned single_failures=0;
    for(unsigned pos=0;pos<N;++pos) {
        auto noisy=x;noisy[pos]=-noisy[pos];
        single_failures += errors(decode(noisy,Sweeps),tx)!=0;
    }
    require(single_failures==0,"single sign error regression");
    std::cout<<"PASS: structural, clean, symmetry and 256 single-error checks\n";

    manifest<<"N=256\nK=128\nZ=32\nbeta_integer=4\nllr_scale=8\nsweeps=6\nearly_stop=false\n"
        <<"APP_clip=none\nC2V_clip=none\ninput_clip=[-32767,32767]\nseed="<<Seed
        <<"\nframes_per_snr="<<Count<<"\nsnr_EbN0_dB=0,2,4,6\n"
        <<"layout=frame-major, node 0..255\nfile_format=one decimal scalar per line, NOT PLIO CSV\n"
        <<"normal_distribution may differ across C++ standard libraries; reuse exported input files\n"
        <<"matrix_rowPtr=";
    for(auto v:params::rowPtr)manifest<<v<<',';
    manifest<<"\nmatrix_rowVar=";for(auto v:params::rowVar)manifest<<v<<',';manifest<<'\n';
    summary<<"EbN0_dB,frames,sweeps,frame_errors,coded_bit_errors,information_bit_errors,syndrome_valid,wrong_valid,input_clips,state_i16_exceeded,arithmetic_i16_exceeded,max_APP,max_q,max_R,max_updated,max_delta,max_sub_then_add\n";
    frames<<"frame_id,EbN0_dB,index_in_snr,bit_errors,information_errors,syndrome_valid,max_APP,max_q,max_R,max_updated,max_delta,max_sub_then_add\n";
    std::mt19937 rng(Seed);unsigned frame_id=0;
    for(double db:{0.,2.,4.,6.}) {
        const double variance=1.0/std::pow(10.,db/10.); // BPSK Es=1, rate=1/2.
        std::normal_distribution<double> noise(0.,std::sqrt(variance));
        unsigned fe=0,be=0,ie=0,valid=0,wrong=0,clips=0,state_over=0,arith_over=0;
        Stats peaks;
        for(unsigned f=0;f<Count;++f,++frame_id) {
            for(auto& b:u)b=static_cast<uint8_t>(rng()&1U);
            const auto word=ccsds_z32_test::encode(u);
            for(unsigned v=0;v<N;++v) {
                const double received=(word[v]?-1.:1.)+noise(rng);
                const auto quant=std::llround(8.*2.*received/variance);
                clips += quant < -32767 || quant > 32767;
                x[v]=static_cast<int16_t>(std::max(-32767LL,std::min(32767LL,quant)));
            }
            Stats s;const auto app=decode(x,Sweeps,&s); // ALWAYS all six sweeps.
            const unsigned e=errors(app,word);unsigned information_errors=0;
            for(unsigned v=0;v<128;++v)information_errors += ((app[v]<0)!=(word[v]!=0));
            const bool ok=syndrome_ok(app);
            fe+=e!=0;be+=e;ie+=information_errors;valid+=ok;wrong+=ok&&e!=0;
            state_over+=state_peak(s)>32767;arith_over+=arithmetic_peak(s)>32767;
            merge(peaks,s);
            // Exact sign symmetry also tested on noisy frames, without zero-tie hard decisions.
            if(f<4) {
                InputFrame transformed=x;
                for(unsigned v=0;v<N;++v)if(word[v])transformed[v]=-transformed[v];
                const auto symmetric=decode(transformed,Sweeps);
                for(unsigned v=0;v<N;++v)require(app[v]==(word[v]?-symmetric[v]:symmetric[v]),"noisy APP symmetry");
            }
            frames<<frame_id<<','<<db<<','<<f<<','<<e<<','<<information_errors<<','<<ok<<','
                <<s.max_abs_app<<','<<s.max_abs_q<<','<<s.max_abs_r<<','<<s.max_abs_updated<<','<<s.max_abs_delta<<','<<s.max_abs_sub_then_add<<'\n';
            for(unsigned v=0;v<N;++v) {
                input<<x[v]<<'\n';golden<<app[v]<<'\n';hard<<(app[v]<0)<<'\n';transmitted<<unsigned(word[v])<<'\n';
            }
        }
        summary<<db<<','<<Count<<','<<Sweeps<<','<<fe<<','<<be<<','<<ie<<','<<valid<<','<<wrong<<','<<clips<<','<<state_over<<','<<arith_over<<','
            <<peaks.max_abs_app<<','<<peaks.max_abs_q<<','<<peaks.max_abs_r<<','<<peaks.max_abs_updated<<','<<peaks.max_abs_delta<<','<<peaks.max_abs_sub_then_add<<'\n';
        std::cout<<"EbN0_dB="<<db<<" frames="<<Count<<" sweeps=6 FE="<<fe<<" BE="<<be
            <<" syndrome_valid="<<valid<<" wrong_valid="<<wrong<<" state_i16_exceeded="<<state_over
            <<" arithmetic_i16_exceeded="<<arith_over<<" max_APP="<<peaks.max_abs_app<<" max_q="<<peaks.max_abs_q<<" max_R="<<peaks.max_abs_r<<'\n';
    }
    for(auto* f:{&summary,&frames,&input,&golden,&hard,&transmitted,&manifest})f->close();
    std::cout<<"PASS: host checks and fixed-six-sweep dataset export. Not an int16/AIE qualification.\n";
} catch(const std::exception& e) {
    std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;
}
