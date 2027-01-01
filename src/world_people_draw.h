// See world_people.h. Declared here because the drawing hook comes before the game's memory.
namespace world_people {
struct Draw {
    GLint source=0;float* first=nullptr;
    Draw(GLenum mode,GLsizei count,GLenum type,const void* indices);
    ~Draw();
    Draw(const Draw&)=delete;Draw& operator=(const Draw&)=delete;
};
}
