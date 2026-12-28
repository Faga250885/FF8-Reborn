#pragma once
// State the engine changes through GLEW entries rather than
// OPENGL32 imports. GLEW keeps its entry points in one table inside the
// engine image, next to the framebuffer entries the mod already observes.
// Each entry is found by its value in that table and replaced with a
// forwarding observer. A value is used only while every observer is still in
// place; anything unknown is read from the driver as before.
namespace glew_state {
static bool installed=false;
static GLint active=-1,client=-1,program=-1,array_buffer=-1,element_buffer=-1,vertex_array=-1;
static void forget(){active=client=program=array_buffer=element_buffer=vertex_array=-1;}

struct Patch {size_t rva;void* callback;};
static std::vector<Patch> patches;
static char failure[96]="";

// Index 0 forwards the core entry, index 1 its extension alias when the
// driver returns a different function for it.
static PFNGLACTIVETEXTUREPROC original_active[2];
static PFNGLCLIENTACTIVETEXTUREPROC original_client[2];
static PFNGLUSEPROGRAMPROC original_program[2];
static PFNGLBINDBUFFERPROC original_buffer[2];
static PFNGLBINDVERTEXARRAYPROC original_vertex_array[2];
static PFNGLBLENDEQUATIONPROC original_equation[2];
static PFNGLBLENDEQUATIONSEPARATEPROC original_equation_separate[2];
static PFNGLBLENDFUNCSEPARATEPROC original_func_separate[2];
static PFNGLBLENDCOLORPROC original_color[2];

// Set by geometry.cpp: called after an observed change so the fixed state
// cache and the client array copy can follow it.
static void (*blend_equation_changed)(GLenum,GLenum)=nullptr;
static void (*blend_func_changed)(GLenum,GLenum,GLenum,GLenum)=nullptr;
static void (*blend_color_changed)()=nullptr;
static void (*vertex_array_changed)(GLint from,GLint to)=nullptr;
static void (*buffer_changed)(GLenum)=nullptr;
// A uniform of the current program was set: its location and new value, or null when only the change is known.
static void (*uniform_changed)(GLint,const GLfloat*,const GLint*,unsigned)=nullptr;
static void (*attachment_changed)()=nullptr;
static void (*texture_names_changed)(GLsizei,const GLuint*)=nullptr;
// Stencil state set through GLEW entries, and textures bound through the
// EXT_texture_object entry: the observers only forget what they knew.
static void (*stencil_changed)()=nullptr;
static void (*texture_binding_changed)()=nullptr;
static PFNGLSTENCILFUNCSEPARATEPROC original_stencil_func;
static PFNGLSTENCILOPSEPARATEPROC original_stencil_op,original_stencil_op_ati;
static PFNGLSTENCILMASKSEPARATEPROC original_stencil_mask;
static PFNGLSTENCILFUNCSEPARATEATIPROC original_stencil_func_ati;
static PFNGLACTIVESTENCILFACEEXTPROC original_stencil_face;
static PFNGLBINDTEXTUREEXTPROC original_bind_texture_ext;
static void stencil_forget(){if(stencil_changed)stencil_changed();}
static void APIENTRY stencil_func_separate(GLenum face,GLenum func,GLint ref,GLuint mask){original_stencil_func(face,func,ref,mask);stencil_forget();}
static void APIENTRY stencil_op_separate(GLenum face,GLenum a,GLenum b,GLenum c){original_stencil_op(face,a,b,c);stencil_forget();}
static void APIENTRY stencil_op_separate_ati(GLenum face,GLenum a,GLenum b,GLenum c){original_stencil_op_ati(face,a,b,c);stencil_forget();}
static void APIENTRY stencil_mask_separate(GLenum face,GLuint mask){original_stencil_mask(face,mask);stencil_forget();}
static void APIENTRY stencil_func_separate_ati(GLenum front,GLenum back,GLint ref,GLuint mask){original_stencil_func_ati(front,back,ref,mask);stencil_forget();}
static void APIENTRY active_stencil_face(GLenum face){original_stencil_face(face);stencil_forget();}
static void APIENTRY bind_texture_ext(GLenum target,GLuint id){original_bind_texture_ext(target,id);if(texture_binding_changed)texture_binding_changed();}
// EXT_texture_object entries, observed when GLEW holds them.
static PFNGLGENTEXTURESEXTPROC original_gen_ext;
static PFNGLDELETETEXTURESEXTPROC original_delete_ext;
static void APIENTRY gen_textures_ext(GLsizei count,GLuint* ids){
    original_gen_ext(count,ids);if(texture_names_changed)texture_names_changed(count,ids);
}
static void APIENTRY delete_textures_ext(GLsizei count,const GLuint* ids){
    if(texture_names_changed)texture_names_changed(count,ids);original_delete_ext(count,ids);
}

template<int A> static void APIENTRY active_texture(GLenum unit){original_active[A](unit);active=GLint(unit);}
template<int A> static void APIENTRY client_texture(GLenum unit){original_client[A](unit);client=GLint(unit);}
template<int A> static void APIENTRY use_program(GLuint id){original_program[A](id);program=GLint(id);}
// glUseProgramObjectARB takes a handle: forget the program and read it again.
static PFNGLUSEPROGRAMOBJECTARBPROC original_program_object;
static void APIENTRY use_program_object(GLhandleARB handle){original_program_object(handle);program=-1;}
template<int A> static void APIENTRY bind_buffer(GLenum target,GLuint id){
    original_buffer[A](target,id);
    if(target==GL_ARRAY_BUFFER)array_buffer=GLint(id);
    else if(target==GL_ELEMENT_ARRAY_BUFFER)element_buffer=GLint(id);
    if(buffer_changed)buffer_changed(target);
}
template<int A> static void APIENTRY bind_vertex_array(GLuint id){
    original_vertex_array[A](id);
    // The element buffer and every client array belong to the array object.
    if(vertex_array!=GLint(id))element_buffer=-1;
    if(vertex_array_changed)vertex_array_changed(vertex_array,GLint(id));
    vertex_array=GLint(id);
}
template<int A> static void APIENTRY blend_equation(GLenum mode){
    original_equation[A](mode);if(blend_equation_changed)blend_equation_changed(mode,mode);
}
template<int A> static void APIENTRY blend_equation_separate(GLenum rgb,GLenum alpha){
    original_equation_separate[A](rgb,alpha);if(blend_equation_changed)blend_equation_changed(rgb,alpha);
}
template<int A> static void APIENTRY blend_func_separate(GLenum a,GLenum b,GLenum c,GLenum d){
    original_func_separate[A](a,b,c,d);if(blend_func_changed)blend_func_changed(a,b,c,d);
}
template<int A> static void APIENTRY blend_color(GLfloat r,GLfloat g,GLfloat b,GLfloat a){
    original_color[A](r,g,b,a);if(blend_color_changed)blend_color_changed();
}

// Uniform values and framebuffer attachments: every entry that can change them, core and extension names.
static void told(GLint at,const GLfloat* f,const GLint* i,unsigned n){if(uniform_changed)uniform_changed(at,f,i,n);}
#define UNIFORM_ENTRIES(X) \
    X(1f,PFNGLUNIFORM1FPROC,(GLint l,GLfloat a),(l,a),const GLfloat v[]={a};told(l,v,nullptr,1);) \
    X(2f,PFNGLUNIFORM2FPROC,(GLint l,GLfloat a,GLfloat b),(l,a,b),const GLfloat v[]={a,b};told(l,v,nullptr,2);) \
    X(3f,PFNGLUNIFORM3FPROC,(GLint l,GLfloat a,GLfloat b,GLfloat c),(l,a,b,c),const GLfloat v[]={a,b,c};told(l,v,nullptr,3);) \
    X(4f,PFNGLUNIFORM4FPROC,(GLint l,GLfloat a,GLfloat b,GLfloat c,GLfloat d),(l,a,b,c,d),const GLfloat v[]={a,b,c,d};told(l,v,nullptr,4);) \
    X(1i,PFNGLUNIFORM1IPROC,(GLint l,GLint a),(l,a),const GLint v[]={a};told(l,nullptr,v,1);) \
    X(2i,PFNGLUNIFORM2IPROC,(GLint l,GLint a,GLint b),(l,a,b),const GLint v[]={a,b};told(l,nullptr,v,2);) \
    X(3i,PFNGLUNIFORM3IPROC,(GLint l,GLint a,GLint b,GLint c),(l,a,b,c),const GLint v[]={a,b,c};told(l,nullptr,v,3);) \
    X(4i,PFNGLUNIFORM4IPROC,(GLint l,GLint a,GLint b,GLint c,GLint d),(l,a,b,c,d),const GLint v[]={a,b,c,d};told(l,nullptr,v,4);) \
    X(1fv,PFNGLUNIFORM1FVPROC,(GLint l,GLsizei n,const GLfloat* v),(l,n,v),told(n==1?l:-2,v,nullptr,1);) \
    X(2fv,PFNGLUNIFORM2FVPROC,(GLint l,GLsizei n,const GLfloat* v),(l,n,v),told(n==1?l:-2,v,nullptr,2);) \
    X(3fv,PFNGLUNIFORM3FVPROC,(GLint l,GLsizei n,const GLfloat* v),(l,n,v),told(n==1?l:-2,v,nullptr,3);) \
    X(4fv,PFNGLUNIFORM4FVPROC,(GLint l,GLsizei n,const GLfloat* v),(l,n,v),told(n==1?l:-2,v,nullptr,4);) \
    X(1iv,PFNGLUNIFORM1IVPROC,(GLint l,GLsizei n,const GLint* v),(l,n,v),told(n==1?l:-2,nullptr,v,1);) \
    X(2iv,PFNGLUNIFORM2IVPROC,(GLint l,GLsizei n,const GLint* v),(l,n,v),told(n==1?l:-2,nullptr,v,2);) \
    X(3iv,PFNGLUNIFORM3IVPROC,(GLint l,GLsizei n,const GLint* v),(l,n,v),told(n==1?l:-2,nullptr,v,3);) \
    X(4iv,PFNGLUNIFORM4IVPROC,(GLint l,GLsizei n,const GLint* v),(l,n,v),told(n==1?l:-2,nullptr,v,4);) \
    X(Matrix2fv,PFNGLUNIFORMMATRIX2FVPROC,(GLint l,GLsizei n,GLboolean t,const GLfloat* v),(l,n,t,v),told(n==1&&!t?l:-2,v,nullptr,4);) \
    X(Matrix3fv,PFNGLUNIFORMMATRIX3FVPROC,(GLint l,GLsizei n,GLboolean t,const GLfloat* v),(l,n,t,v),told(n==1&&!t?l:-2,v,nullptr,9);) \
    X(Matrix4fv,PFNGLUNIFORMMATRIX4FVPROC,(GLint l,GLsizei n,GLboolean t,const GLfloat* v),(l,n,t,v),told(n==1&&!t?l:-2,v,nullptr,16);)
#define UNIFORM_OBSERVER(name,type,params,args,...) static type original_uniform_##name[2]; \
    template<int A> static void APIENTRY uniform_##name params{original_uniform_##name[A] args;__VA_ARGS__}
UNIFORM_ENTRIES(UNIFORM_OBSERVER)
#undef UNIFORM_OBSERVER
static PFNGLFRAMEBUFFERTEXTURE2DPROC original_attach[2];
template<int A> static void APIENTRY attach(GLenum a,GLenum b,GLenum c,GLuint d,GLint e){original_attach[A](a,b,c,d,e);if(attachment_changed)attachment_changed();}
static PFNGLFRAMEBUFFERRENDERBUFFERPROC original_attach_buffer[2];
template<int A> static void APIENTRY attach_buffer(GLenum a,GLenum b,GLenum c,GLuint d){original_attach_buffer[A](a,b,c,d);if(attachment_changed)attachment_changed();}

// The GLEW table of the supported engines lies around the framebuffer
// entries. Search a window of that size for exact entry values.
static bool table(size_t& low,size_t& high){
    if(!engine||!engine_layout||!engine_layout->framebuffer_bind)return false;
    const size_t anchor=engine_layout->framebuffer_bind;
    low=anchor>0x8000?anchor-0x8000:0;high=anchor+0x8000;
    for(size_t at=low;at<high;){
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<BYTE*>(engine)+at,&info,sizeof(info))||info.AllocationBase!=engine||info.Type!=MEM_IMAGE||
           info.State!=MEM_COMMIT||(info.Protect!=PAGE_READWRITE&&info.Protect!=PAGE_WRITECOPY))return false;
        const size_t next=size_t(reinterpret_cast<BYTE*>(info.BaseAddress)-reinterpret_cast<BYTE*>(engine))+info.RegionSize;
        if(next<=at)return false;
        at=next;
    }
    return true;
}
static std::vector<size_t> find(size_t low,size_t high,const void* value){
    std::vector<size_t> found;
    if(!value)return found;
    for(size_t at=low;at+sizeof(void*)<=high;at+=sizeof(void*))
        if(*reinterpret_cast<void* volatile*>(reinterpret_cast<BYTE*>(engine)+at)==value)found.push_back(at);
    return found;
}
// Every table entry holding the core function or its extension alias is
// observed. The core entry must be present; the alias is optional.
template<class Fn>
static bool locate(size_t low,size_t high,const char* name,const char* alias,Fn core_callback,Fn alias_callback,
                   Fn (&original)[2],std::vector<Patch>& planned,bool required=true){
    const auto value=reinterpret_cast<Fn>(wglGetProcAddress(name));
    if(uintptr_t(value)<=3||uintptr_t(value)==UINTPTR_MAX){snprintf(failure,sizeof(failure),"%s unavailable",name);return false;}
    const auto slots=find(low,high,reinterpret_cast<const void*>(value));
    if((required&&slots.empty())||slots.size()>4){snprintf(failure,sizeof(failure),"%s in %u entries",name,unsigned(slots.size()));return false;}
    original[0]=original[1]=value;
    for(size_t rva:slots)planned.push_back({rva,reinterpret_cast<void*>(core_callback)});
    if(alias){
        const auto other=reinterpret_cast<Fn>(wglGetProcAddress(alias));
        if(uintptr_t(other)>3&&uintptr_t(other)!=UINTPTR_MAX&&other!=value){
            const auto alias_slots=find(low,high,reinterpret_cast<const void*>(other));
            if(alias_slots.size()>4){snprintf(failure,sizeof(failure),"%s in %u entries",alias,unsigned(alias_slots.size()));return false;}
            original[1]=other;
            for(size_t rva:alias_slots)planned.push_back({rva,reinterpret_cast<void*>(alias_callback)});
        }
    }
    return true;
}
// An entry the engine may hold. Absent from the driver or the table is
// fine; a slot already planned for another observer keeps that observer.
template<class Fn>
static bool optional(size_t low,size_t high,const char* name,Fn hook,Fn& original,std::vector<Patch>& planned){
    const auto value=reinterpret_cast<Fn>(wglGetProcAddress(name));
    if(uintptr_t(value)<=3||uintptr_t(value)==UINTPTR_MAX)return true;
    const auto slots=find(low,high,reinterpret_cast<const void*>(value));
    if(slots.size()>4){snprintf(failure,sizeof(failure),"%s in %u entries",name,unsigned(slots.size()));return false;}
    original=value;
    for(size_t rva:slots){
        bool taken=false;
        for(const auto& p:planned)taken|=p.rva==rva;
        if(!taken)planned.push_back({rva,reinterpret_cast<void*>(hook)});
    }
    return true;
}
static bool intact(){
    if(!installed)return false;
    for(const auto& p:patches)
        if(*reinterpret_cast<void* volatile*>(reinterpret_cast<BYTE*>(engine)+p.rva)!=p.callback){installed=false;forget();return false;}
    return true;
}
static void install(){
    if(installed&&intact())return;
    installed=false;forget();patches.clear();
    size_t low=0,high=0;
    if(!table(low,high)){snprintf(failure,sizeof(failure),"table window not writable");return;}
    std::vector<Patch> planned;
#define LOCATE(name,alias,hook,original,...) locate(low,high,name,alias,hook<0>,hook<1>,original,planned,##__VA_ARGS__)
    const bool located=
        LOCATE("glActiveTexture","glActiveTextureARB",active_texture,original_active)&&
        LOCATE("glClientActiveTexture","glClientActiveTextureARB",client_texture,original_client)&&
        LOCATE("glUseProgram",nullptr,use_program,original_program)&&
        LOCATE("glBindBuffer","glBindBufferARB",bind_buffer,original_buffer)&&
        LOCATE("glBlendEquation","glBlendEquationEXT",blend_equation,original_equation)&&
        LOCATE("glBlendEquationSeparate","glBlendEquationSeparateEXT",blend_equation_separate,original_equation_separate)&&
        LOCATE("glBlendFuncSeparate","glBlendFuncSeparateEXT",blend_func_separate,original_func_separate)&&
        LOCATE("glBlendColor","glBlendColorEXT",blend_color,original_color)&&
        // Vertex array objects are optional for this engine.
        LOCATE("glBindVertexArray","glBindVertexArrayAPPLE",bind_vertex_array,original_vertex_array,false);
#undef LOCATE
    if(!located)return;
    {
        const auto object=reinterpret_cast<PFNGLUSEPROGRAMOBJECTARBPROC>(wglGetProcAddress("glUseProgramObjectARB"));
        if(uintptr_t(object)>3&&uintptr_t(object)!=UINTPTR_MAX&&reinterpret_cast<const void*>(object)!=reinterpret_cast<const void*>(original_program[0])){
            const auto slots=find(low,high,reinterpret_cast<const void*>(object));
            if(slots.size()>4){snprintf(failure,sizeof(failure),"glUseProgramObjectARB in %u entries",unsigned(slots.size()));return;}
            original_program_object=object;
            for(size_t rva:slots)planned.push_back({rva,reinterpret_cast<void*>(use_program_object)});
        }
    }
    if(!optional(low,high,"glStencilFuncSeparate",stencil_func_separate,original_stencil_func,planned)||
       !optional(low,high,"glStencilOpSeparate",stencil_op_separate,original_stencil_op,planned)||
       !optional(low,high,"glStencilMaskSeparate",stencil_mask_separate,original_stencil_mask,planned)||
       !optional(low,high,"glStencilOpSeparateATI",stencil_op_separate_ati,original_stencil_op_ati,planned)||
       !optional(low,high,"glStencilFuncSeparateATI",stencil_func_separate_ati,original_stencil_func_ati,planned)||
       !optional(low,high,"glActiveStencilFaceEXT",active_stencil_face,original_stencil_face,planned)||
       !optional(low,high,"glBindTextureEXT",bind_texture_ext,original_bind_texture_ext,planned))return;
#define UNIFORM_LOCATE(name,...) if(!optional(low,high,"glUniform" #name,uniform_##name<0>,original_uniform_##name[0],planned)|| \
        !optional(low,high,"glUniform" #name "ARB",uniform_##name<1>,original_uniform_##name[1],planned))return;
    UNIFORM_ENTRIES(UNIFORM_LOCATE)
#undef UNIFORM_LOCATE
    if(!optional(low,high,"glFramebufferTexture2D",attach<0>,original_attach[0],planned)||
       !optional(low,high,"glFramebufferTexture2DEXT",attach<1>,original_attach[1],planned)||
       !optional(low,high,"glFramebufferRenderbuffer",attach_buffer<0>,original_attach_buffer[0],planned)||
       !optional(low,high,"glFramebufferRenderbufferEXT",attach_buffer<1>,original_attach_buffer[1],planned))return;
    {
        const auto gen=reinterpret_cast<PFNGLGENTEXTURESEXTPROC>(wglGetProcAddress("glGenTexturesEXT"));
        const auto erase=reinterpret_cast<PFNGLDELETETEXTURESEXTPROC>(wglGetProcAddress("glDeleteTexturesEXT"));
        if(uintptr_t(gen)>3&&uintptr_t(gen)!=UINTPTR_MAX){
            const auto slots=find(low,high,reinterpret_cast<const void*>(gen));
            if(slots.size()>4)return;
            original_gen_ext=gen;for(size_t rva:slots)planned.push_back({rva,reinterpret_cast<void*>(gen_textures_ext)});
        }
        if(uintptr_t(erase)>3&&uintptr_t(erase)!=UINTPTR_MAX){
            const auto slots=find(low,high,reinterpret_cast<const void*>(erase));
            if(slots.size()>4)return;
            original_delete_ext=erase;for(size_t rva:slots)planned.push_back({rva,reinterpret_cast<void*>(delete_textures_ext)});
        }
    }
    for(const auto& p:planned){
        auto slot=reinterpret_cast<void* volatile*>(reinterpret_cast<BYTE*>(engine)+p.rva);
        void* current=*slot;
        if(current!=p.callback&&InterlockedCompareExchangePointer(slot,p.callback,current)!=current)return;
        patches.push_back(p);
    }
    failure[0]=0;installed=true;
}
}
