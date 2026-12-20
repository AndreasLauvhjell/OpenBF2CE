// [TEMP] [CHOSEN, not recovered] Executes the pinned segment solver's numeric operations.
#include "line_distance_reference.h"
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <vector>
namespace line_distance_reference { namespace {
enum class Op {
    LoadFloat,LoadStack,LoadOne,LoadZero,Swap,StoreStackPop,StoreFloatPop,StoreFloat,
    Absolute,Negate,SquareRoot,Compare,ComparePop,
    Add,Multiply,Subtract,ReverseSubtract,Divide,ReverseDivide,
    AddFloat,MultiplyFloat,SubtractFloat,ReverseSubtractFloat,DivideFloat,ReverseDivideFloat,
    AddPop,MultiplyPop,SubtractPop,ReverseSubtractPop,DividePop,ReverseDividePop,
    LoadBits,StoreBits,AndNot,CompareFloat,CompareRegisters,FlipSignByte,LoadPointer,
    StoreRegister,StoreImmediate,LoadImmediate,CopyRegister,Address,ZeroRegister,Increment,CompareInteger,Basis,
    Jump,Below,BelowEqual,Above,AboveEqual,Equal,NotEqual,Unordered,SquareRootFloat,Return
};
struct Word {std::uint32_t address,bits;};
struct Instruction {std::uint32_t address;Op op;unsigned destination,source;int base;std::int64_t offset;};
#include "line_distance_program.inc"
#include "capsule_edge_program.inc"
#include "orthonormal_basis_program.inc"
#include "look_at_program.inc"
unsigned bits(float value){unsigned result;std::memcpy(&result,&value,4);return result;}
float number(unsigned value){float result;std::memcpy(&result,&value,4);return result;}
long double root(long double value){long double result;__asm__ volatile("fsqrt":"=t"(result):"0"(value));return result;}
struct Machine {
    std::uint32_t registers[11]={};std::map<std::uint32_t,unsigned char> memory;
    std::vector<long double> values;bool below=false,equal=false,unordered=false;
    const Instruction* instructions=program;
    std::size_t instructionCount=sizeof(program)/sizeof(program[0]);
    Basis basis=nullptr;
    std::uint32_t address=0;
    [[noreturn]] void invalid() const {
        std::fprintf(stderr,"line_distance_reference::evaluate: invalid state at %08X\n",address);std::abort();
    }
    void put(std::uint32_t location,unsigned value){for(unsigned i=0;i<4;++i)memory[location+i]=static_cast<unsigned char>(value>>(8*i));}
    unsigned get(std::uint32_t location) const {
        unsigned value=0;
        for(unsigned i=0;i<4;++i){const auto found=memory.find(location+i);if(found==memory.end())invalid();value|=unsigned(found->second)<<(8*i);}
        return value;
    }
    std::uint32_t location(const Instruction& op) const {
        return (op.base<0?0:registers[op.base])+static_cast<std::uint32_t>(op.offset);
    }
    long double& at(unsigned i){if(i>=values.size())invalid();return values[i];}
    void push(long double value){if(values.size()==8)invalid();values.insert(values.begin(),value);}
    void pop(){if(values.empty())invalid();values.erase(values.begin());}
    void compare(long double a,long double b){unordered=std::isnan(a)||std::isnan(b);below=unordered||a<b;equal=unordered||a==b;}
    long double arithmetic(Op op,long double a,long double b) const {
        volatile long double result;
        switch(op)
        {
        case Op::Add:case Op::AddFloat:case Op::AddPop:result=a+b;break;
        case Op::Multiply:case Op::MultiplyFloat:case Op::MultiplyPop:result=a*b;break;
        case Op::Subtract:case Op::SubtractFloat:case Op::SubtractPop:result=a-b;break;
        case Op::ReverseSubtract:case Op::ReverseSubtractFloat:case Op::ReverseSubtractPop:result=b-a;break;
        case Op::Divide:case Op::DivideFloat:case Op::DividePop:result=a/b;break;
        case Op::ReverseDivide:case Op::ReverseDivideFloat:case Op::ReverseDividePop:result=b/a;break;
        default:invalid();
        }
        return result;
    }
    void store(const Instruction& op){volatile float value=static_cast<float>(at(0));put(location(op)+op.destination*registers[op.source],bits(value));}
    dice::hfe::Vec3 vector(std::uint32_t p) const {return {number(get(p)),number(get(p+4)),number(get(p+8))};}
    void vector(std::uint32_t p,const dice::hfe::Vec3& v){put(p,bits(v.x));put(p+4,bits(v.y));put(p+8,bits(v.z));}
    void run()
    {
        std::size_t index=0,steps=0;
        while(index<instructionCount && ++steps<4096)
        {
            const Instruction& op=instructions[index++];address=op.address;bool branch=false;
            switch(op.op)
            {
            case Op::LoadFloat:push(number(get(location(op))));break;
            case Op::LoadStack:{const long double copy=at(op.source);push(copy);break;}
            case Op::LoadOne:push(1);break;
            case Op::LoadZero:push(0);break;
            case Op::Swap:std::swap(at(0),at(op.destination));break;
            case Op::StoreStackPop:at(op.destination)=at(0);pop();break;
            case Op::StoreFloat:store(op);break;
            case Op::StoreFloatPop:store(op);pop();break;
            case Op::Absolute:at(0)=std::fabs(at(0));break;
            case Op::Negate:at(0)=-at(0);break;
            case Op::SquareRoot:at(0)=root(at(0));break;
            case Op::Compare:compare(at(0),at(op.source));break;
            case Op::ComparePop:compare(at(0),at(op.source));pop();break;
            case Op::Add:case Op::Multiply:case Op::Subtract:case Op::ReverseSubtract:case Op::Divide:case Op::ReverseDivide:
                at(op.destination)=arithmetic(op.op,at(op.destination),at(op.source));break;
            case Op::AddFloat:case Op::MultiplyFloat:case Op::SubtractFloat:case Op::ReverseSubtractFloat:case Op::DivideFloat:case Op::ReverseDivideFloat:
                at(0)=arithmetic(op.op,at(0),number(get(location(op))));break;
            case Op::AddPop:case Op::MultiplyPop:case Op::SubtractPop:case Op::ReverseSubtractPop:case Op::DividePop:case Op::ReverseDividePop:
                at(op.destination)=arithmetic(op.op,at(op.destination),at(0));pop();break;
            case Op::LoadBits:case Op::LoadPointer:registers[op.destination]=get(location(op));break;
            case Op::StoreBits:put(location(op),registers[op.destination]);break;
            case Op::StoreRegister:put(location(op),registers[op.destination]);break;
            case Op::StoreImmediate:put(location(op),op.destination);break;
            case Op::LoadImmediate:registers[op.destination]=static_cast<std::uint32_t>(op.offset);break;
            case Op::CopyRegister:registers[op.destination]=registers[op.source];break;
            case Op::Address:registers[op.destination]=location(op);break;
            case Op::ZeroRegister:
                registers[op.destination]=0;if(!op.source){below=false;equal=true;unordered=false;}break;
            case Op::Increment:++registers[op.destination];equal=registers[op.destination]==0;unordered=false;break;
            case Op::CompareInteger:
                below=registers[op.destination]<static_cast<std::uint32_t>(op.offset);
                equal=registers[op.destination]==static_cast<std::uint32_t>(op.offset);unordered=false;break;
            case Op::AndNot:registers[op.destination]=~registers[op.destination]&registers[op.source];break;
            case Op::CompareFloat:compare(number(registers[op.destination]),number(get(location(op))));break;
            case Op::CompareRegisters:compare(number(registers[op.destination]),number(registers[op.source]));break;
            case Op::FlipSignByte: {
                auto found=memory.find(location(op));if(found==memory.end())invalid();found->second^=0x80;break;
            }
            case Op::SquareRootFloat:push(::sqrtf(number(get(location(op)))));break;
            case Op::Basis: {
                if(!basis || !values.empty())invalid();
                const unsigned p=registers[5],a=get(p),b=get(p+4),c=get(p+8);
                auto x=vector(a),y=vector(b),z=vector(c);basis(x,y,z,get(p+12)!=0);
                vector(a,x);vector(b,y);vector(c,z);break;
            }
            case Op::Jump:branch=true;break;
            case Op::Below:branch=below;break;
            case Op::BelowEqual:branch=below||equal;break;
            case Op::Above:branch=!below&&!equal;break;
            case Op::AboveEqual:branch=!below;break;
            case Op::Equal:branch=equal;break;
            case Op::NotEqual:branch=!equal;break;
            case Op::Unordered:branch=unordered;break;
            case Op::Return:return;
            }
            if(branch)
            {
                const auto target=static_cast<std::uint32_t>(op.offset);
                const auto next=std::lower_bound(instructions,instructions+instructionCount,target,
                    [](const Instruction& i,std::uint32_t value){return i.address<value;});
                if(next==instructions+instructionCount)invalid();index=static_cast<std::size_t>(next-instructions);
            }
        }
        invalid();
    }
};
}
Result evaluate(const dice::hfe::Vec3& p0,const dice::hfe::Vec3& p1,
                const dice::hfe::Vec3& q0,const dice::hfe::Vec3& q1)
{
    Machine machine;machine.registers[4]=0x10000;machine.registers[5]=0x11000;
    for(const auto& word:constants)machine.put(word.address,word.bits);
    const dice::hfe::Vec3* inputs[]={&p0,&p1,&q0,&q1};
    for(unsigned i=0;i<4;++i)
    {
        const unsigned location=(i+1)*0x1000;machine.put(0x10008+4*i,location);
        machine.put(location,bits(inputs[i]->x));machine.put(location+4,bits(inputs[i]->y));machine.put(location+8,bits(inputs[i]->z));
    }
    machine.put(0x10018,0x5000);machine.put(0x1001c,0x6000);
    machine.run();if(machine.values.size()!=1)machine.invalid();
    return Result{machine.at(0),number(machine.get(0x5000)),number(machine.get(0x6000))};
}
CapsuleResult capsule(const dice::hfe::Vec3& start,const dice::hfe::Vec3& axis,
                      const dice::hfe::Vec3& edgeStart,const dice::hfe::Vec3& edgeAxis,float radius,Basis basis)
{
    Machine machine;machine.registers[4]=0x10000;machine.registers[5]=0x11000;
    machine.instructions=capsule_program;machine.instructionCount=sizeof(capsule_program)/sizeof(capsule_program[0]);
    machine.basis=basis;
    for(const auto& word:capsule_constants)machine.put(word.address,word.bits);
    const dice::hfe::Vec3* inputs[]={&start,&axis,&edgeStart,&edgeAxis};
    for(unsigned i=0;i<4;++i){const unsigned p=(i+1)*0x1000;machine.put(0x10008+4*i,p);machine.vector(p,*inputs[i]);}
    machine.put(0x10018,bits(radius));machine.put(0x1001c,0x5000);
    machine.put(0x5000,bits(91.f));machine.put(0x5004,bits(92.f));
    machine.run();if(!machine.values.empty())machine.invalid();
    return CapsuleResult{static_cast<int>(machine.registers[0]),{number(machine.get(0x5000)),number(machine.get(0x5004))}};
}
BasisResult orthonormalBasis(const dice::hfe::Vec3 (&inputs)[3],unsigned a,unsigned b,unsigned c)
{
    Machine machine;machine.registers[4]=0x10000;machine.registers[5]=0x11000;
    machine.instructions=basis_program;machine.instructionCount=sizeof(basis_program)/sizeof(basis_program[0]);
    for(const auto& word:basis_constants)machine.put(word.address,word.bits);
    for(unsigned i=0;i<3;++i)machine.vector((i+1)*0x1000,inputs[i]);
    machine.put(0x10008,(a+1)*0x1000);machine.put(0x1000c,(b+1)*0x1000);machine.put(0x10010,(c+1)*0x1000);
    machine.run();if(!machine.values.empty())machine.invalid();
    const unsigned raw=machine.registers[0];int code;std::memcpy(&code,&raw,4);
    return BasisResult{code,{machine.vector(0x1000),machine.vector(0x2000),machine.vector(0x3000)}};
}
dice::hfe::Mat4 lookAt(const dice::hfe::Mat4& initial,const dice::hfe::Vec3 (&inputs)[3],int eye,int target,int up)
{
    Machine machine;machine.registers[4]=0x10000;machine.registers[5]=0x11000;
    machine.instructions=look_program;machine.instructionCount=sizeof(look_program)/sizeof(look_program[0]);
    for(const auto& word:look_constants)machine.put(word.address,word.bits);
    for(unsigned i=0;i<16;++i)machine.put(0x4000+4*i,bits(initial.m[i]));
    const int aliases[]={eye,target,up};machine.put(0x10008,0x4000);
    for(unsigned i=0;i<3;++i){const unsigned p=aliases[i]<0?(i+1)*0x1000:0x4000+4*aliases[i];
        machine.vector((i+1)*0x1000,inputs[i]);machine.put(0x1000c+4*i,p);}
    machine.run();if(!machine.values.empty())machine.invalid();
    dice::hfe::Mat4 output;for(unsigned i=0;i<16;++i)output.m[i]=number(machine.get(0x4000+4*i));
    return output;
}
}
#endif
