// FFVIII sets an idle delay for the current source frame. Only reclaim the
// portion beyond its deadline that the compositor has already spent drawing.
struct NativeFrameWait {
    double arrival=0, period=0, draw_credit=0;

    void start(int mode,double time,double interval,double rendered,bool continuous){
        period=mode==3?1./15.:mode==6?1./60.:1./30.;
        arrival=time;
        draw_credit=continuous&&interval>period&&interval<period*2.5 ?
            std::min(rendered,interval-period):0.;
    }
    double remaining(double now,double request){
        if(!draw_credit||request<=0||request>period)return request;
        const double over=std::max(0.,now+request-arrival-period);
        const double used=std::min({request,over,draw_credit});
        draw_credit-=used;
        return request-used;
    }
};
static NativeFrameWait native_frame_wait;
