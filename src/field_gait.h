#pragma once
// Included after field_stride.h. Walk and run have separate cursors and
// can have different numbers of keys. Keep the same point in the visible
// stride, including a stride held during brief contact. The native cursor
// can restart anywhere in the new clip, so it only supplies later deltas.
static bool change_gait(Stride& stride,const Sample& s,const Sample& prior,bool moved){
    if(!s.moving_clip()||!stride.gait.model||stride.gait_clip==s.clip||
       s.length<=16||(s.length&15)||stride.gait==s)return false;
    if(!stride.blocked&&(!(stride.gait==prior)||stride.gait_clip!=prior.clip))return false;
    if(!moved&&!Stride::held(s))return false;

    const unsigned length=stride.gait.length;
    const unsigned phase=(stride.phase*s.length+length/2)/length;
    const bool following=Stride::held(s)&&(stride.following||(stride.blocked&&moved));
    if(stride.blocked&&moved)++resumes;
    stride.begin(s);
    stride.following=following;
    // Take one tick at the new speed on a successful step. A clip can
    // be selected before the first displacement, especially on a turn.
    stride.step=stride.cadence(s);
    stride.phase=(phase+(moved?stride.step:0))%s.length;
    return true;
}
