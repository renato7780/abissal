#pragma once
#include <utility>
#include <vector>

// Cada preset lista so o que difere do padrao. Percentuais vao de 0 a 100, tempos em ms.
// wave: 0 seno, 1 triangulo, 2 quadrada, 3 serra, 4 pulso
// driveType: 0 suave, 1 valvula, 2 duro, 3 dobra
// lfoRate: 0=1/1 1=1/2 2=1/4. 3=1/4 4=1/4T 5=1/8. 6=1/8 7=1/8T 8=1/16 9=1/16T 10=1/32
// lfoDest: 0 filtro, 1 volume, 2 FM
struct Preset
{
    const char* category;
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> list {
    { "Sub puro", "Seno Profundo",   { {"gain",0.1} } },
    { "Sub puro", "Triângulo Macio", { {"wave1",1}, {"cutoff",420}, {"attack",6}, {"gain",1.5} } },
    { "Sub puro", "Quadrado Redondo",{ {"wave1",2}, {"cutoff",190}, {"reso",10}, {"attack",5}, {"gain",1.0} } },
    { "Sub puro", "Sub Quente",      { {"driveType",1}, {"drive",32}, {"cutoff",900}, {"clean",30}, {"gain",-3.3} } },
    { "Sub puro", "Sub com Oitava",  { {"wave2",0}, {"oct2",1}, {"level2",35}, {"drive",18}, {"gain",-0.4} } },
    { "Sub puro", "Maré Lenta",      { {"wave1",1}, {"attack",350}, {"release",900}, {"cutoff",260}, {"glide",220}, {"gain",2.1} } },

    { "808", "808 Clássico", { {"pitchAmt",18}, {"pitchDecay",70}, {"click",10}, {"decay",1800}, {"sustain",0}, {"release",350}, {"drive",20}, {"legato",0}, {"gain",1.5} } },
    { "808", "808 Longo",    { {"pitchAmt",12}, {"pitchDecay",90}, {"click",6}, {"decay",4500}, {"sustain",0}, {"release",900}, {"drive",25}, {"glide",140}, {"gain",0.3} } },
    { "808", "808 Trap Sujo",{ {"pitchAmt",24}, {"pitchDecay",55}, {"click",18}, {"decay",1600}, {"sustain",0}, {"release",250}, {"drive",62}, {"cutoff",2600}, {"clean",35}, {"glide",90}, {"gain",-1.5} } },
    { "808", "808 Distorcido",{ {"driveType",2}, {"drive",80}, {"pitchAmt",20}, {"pitchDecay",60}, {"click",20}, {"decay",1500}, {"sustain",0}, {"release",200}, {"cutoff",4200}, {"clean",40}, {"glide",90}, {"gain",-0.8} } },
    { "808", "808 Curto",    { {"pitchAmt",28}, {"pitchDecay",45}, {"click",25}, {"decay",850}, {"sustain",0}, {"release",120}, {"drive",30}, {"legato",0}, {"gain",1.2} } },
    { "808", "Drill Deslizante",{ {"pitchAmt",10}, {"pitchDecay",60}, {"click",12}, {"decay",2800}, {"sustain",0}, {"release",220}, {"drive",48}, {"driveType",1}, {"cutoff",1800}, {"clean",30}, {"glide",200}, {"gain",-3.1} } },

    { "Reese", "Reese Escuro",  { {"wave1",3}, {"wave2",3}, {"oct2",0}, {"level1",70}, {"level2",70}, {"detune",14}, {"cutoff",320}, {"reso",12}, {"clean",55}, {"attack",8}, {"gain",-3.5} } },
    { "Reese", "Reese DnB",     { {"wave1",3}, {"wave2",3}, {"oct2",0}, {"level1",65}, {"level2",65}, {"detune",24}, {"cutoff",850}, {"reso",22}, {"drive",38}, {"clean",60}, {"gain",-4.3} } },
    { "Reese", "Reese Oitavado",{ {"wave1",3}, {"wave2",3}, {"oct2",1}, {"level1",60}, {"level2",50}, {"detune",18}, {"cutoff",620}, {"drive",30}, {"clean",50}, {"gain",-2.7} } },
    { "Reese", "Neuro Tenso",   { {"wave1",3}, {"wave2",4}, {"oct2",0}, {"level1",60}, {"level2",60}, {"detune",32}, {"driveType",3}, {"drive",42}, {"cutoff",1300}, {"reso",38}, {"clean",60}, {"lfoDepth",25}, {"lfoRate",3}, {"lfoShape",1}, {"gain",-3.2} } },

    { "Wobble", "Wobble 1/4",   { {"wave1",3}, {"level1",80}, {"cutoff",1800}, {"reso",35}, {"lfoDepth",75}, {"lfoRate",3}, {"clean",65}, {"drive",25}, {"gain",-2.8} } },
    { "Wobble", "Wobble Tercina",{ {"wave1",2}, {"wave2",3}, {"oct2",1}, {"level2",35}, {"cutoff",2200}, {"reso",42}, {"lfoDepth",80}, {"lfoRate",7}, {"clean",65}, {"drive",35}, {"gain",-4.1} } },
    { "Wobble", "Pulso 1/8",    { {"wave1",1}, {"cutoff",700}, {"lfoDepth",92}, {"lfoRate",6}, {"lfoShape",2}, {"lfoDest",1}, {"drive",30}, {"gain",1.0} } },
    { "Wobble", "Bombeado 1/4", { {"wave1",0}, {"wave2",0}, {"oct2",1}, {"level2",25}, {"lfoDepth",90}, {"lfoRate",3}, {"lfoShape",2}, {"lfoDest",1}, {"drive",22}, {"gain",0.9} } },
    { "Wobble", "Rosnado FM",   { {"wave1",0}, {"wave2",0}, {"oct2",1}, {"fm",72}, {"lfoDepth",85}, {"lfoRate",6}, {"lfoDest",2}, {"cutoff",3000}, {"drive",35}, {"clean",40}, {"gain",-3.9} } },

    { "FM", "Sub Metálico",  { {"wave2",0}, {"oct2",2}, {"fm",38}, {"cutoff",2400}, {"clean",40}, {"envAmt",15}, {"envDecay",180}, {"gain",-2.3} } },
    { "FM", "Garage Orgânico",{ {"wave2",0}, {"oct2",1}, {"fm",48}, {"cutoff",420}, {"envAmt",40}, {"envDecay",160}, {"decay",500}, {"sustain",55}, {"clean",35}, {"gain",-1.3} } },
    { "FM", "UK Oco",        { {"wave1",0}, {"wave2",0}, {"oct2",1}, {"level2",20}, {"fm",58}, {"cutoff",520}, {"reso",25}, {"clean",40}, {"decay",700}, {"sustain",60}, {"gain",-0.6} } },

    { "Pluck", "Techno Rolante",{ {"wave1",3}, {"cutoff",130}, {"envAmt",45}, {"envDecay",170}, {"reso",20}, {"decay",550}, {"sustain",25}, {"release",60}, {"clean",45}, {"drive",20}, {"legato",0}, {"gain",-0.5} } },
    { "Pluck", "House Redondo", { {"wave1",2}, {"cutoff",150}, {"envAmt",38}, {"envDecay",220}, {"decay",700}, {"sustain",30}, {"clean",35}, {"legato",0}, {"gain",0.4} } },
    { "Pluck", "Ácido Grave",   { {"wave1",3}, {"cutoff",180}, {"envAmt",60}, {"envDecay",260}, {"reso",72}, {"drive",35}, {"clean",50}, {"glide",60}, {"legato",0}, {"gain",-3.0} } },
    { "Pluck", "Psy Rápido",    { {"wave1",3}, {"cutoff",110}, {"envAmt",62}, {"envDecay",95}, {"reso",15}, {"decay",450}, {"sustain",0}, {"release",30}, {"clean",50}, {"click",8}, {"legato",0}, {"gain",0.5} } },

    { "Pesado", "Hard Techno",   { {"wave1",0}, {"driveType",2}, {"drive",70}, {"cutoff",1500}, {"pitchAmt",15}, {"pitchDecay",50}, {"clean",45}, {"decay",600}, {"sustain",50}, {"gain",-1.2} } },
    { "Pesado", "Dobra Cósmica", { {"wave1",1}, {"driveType",3}, {"drive",36}, {"cutoff",1600}, {"envAmt",20}, {"envDecay",500}, {"clean",55}, {"gain",-1.8} } },
    { "Pesado", "Muralha",       { {"wave1",2}, {"wave2",3}, {"oct2",0}, {"level2",60}, {"detune",10}, {"drive",55}, {"driveType",1}, {"cutoff",1100}, {"clean",60}, {"gain",-5.3} } },
    { "Pesado", "Monstro",       { {"wave1",4}, {"wave2",0}, {"oct2",1}, {"fm",45}, {"driveType",3}, {"drive",50}, {"cutoff",1400}, {"reso",40}, {"lfoDepth",55}, {"lfoRate",8}, {"lfoShape",1}, {"clean",60}, {"gain",-1.4} } },
    };
    return list;
}
