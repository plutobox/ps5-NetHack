/* Character creation advice from NetHackWiki (Role difficulty, individual
 * roles, Race, Gender, Alignment). Rules and gear follow this tree. */
struct character_role_details {
    const char *difficulty, *playstyle, *gear, *try_tip, *avoid_tip;
};

static const struct character_role_details character_roles[] = {
    { "Challenging", "Your tools uncover valuables. Light armor makes it important to choose your fights.",
      "+2 bullwhip, jacket, fedora, pick-axe, touchstone, tinning kit, sack, rations.",
      "Identify gems with your touchstone.", "Trading blows in your starting jacket." },
    { "Forgiving", "Strong weapons let you handle early enemies in melee. Poison resistance protects against poisoned traps and makes more corpses safe to eat.",
      "Two-handed sword and axe, or battle-axe and short sword. Ring mail and food.",
      "Fight one foe at a time in doorways.", "Taking on groups just because you hit hard." },
    { "Moderate", "You have the strength to fight up close. Your sling softens up enemies before they reach your light armor.",
      "+1 club, +2 sling, flint, rocks, leather armor.",
      "Save flint for tougher targets.", "Letting several enemies close in together." },
    { "Challenging", "Healing magic and poison resistance help you survive. Your scalpel makes prolonged melee risky.",
      "Scalpel, gloves, stethoscope, sleep wand, healing potions, three spellbooks, apples, gold.",
      "Use the sleep wand to escape a dangerous fight.", "Spending all your healing on a losing fight." },
    { "Moderate", "You start with armor and a sword. A saddled pony lets you learn mounted combat.",
      "+1 long sword and lance, mail, helmet, shield, gloves, apples, carrots, saddled pony.",
      "Use the sword on foot while learning to ride.", "Attacking fleeing or helpless enemies and breaking your code." },
    { "Moderate", "Martial arts and a starting spell give you flexible answers. You fight more accurately without weapons or body armor.",
      "+2 gloves, +1 robe, healing potions, food, random scroll and a spellbook of healing, protection, or confuse monster.",
      "Start with martial arts and check spell failure rates.", "Putting on body armor without considering the attack penalty." },
    { "Moderate", "You can tell whether items are blessed or cursed. A mace and two spells give you different ways to approach fights.",
      "Blessed +1 mace, robe, shield, holy water, garlic, wolfsbane, two random spellbooks.",
      "Check whether gear is cursed before wearing it.", "Counting on your random books to give you an attack spell." },
    { "Challenging", "Thrown daggers let you hurt enemies before they reach you. Stealth and a lock pick help you explore.",
      "Short sword, daggers, +1 leather armor, sickness potion, lock pick, sack.",
      "Throw daggers down corridors and retrieve them.", "Closing to melee when you have space to keep throwing." },
    { "Moderate", "Your launcher and ammunition let you fight from a distance. Your cloak can mislead attackers while you reposition.",
      "Dagger, bow and arrows, cloak, and food. Gear varies by race.",
      "Shoot down corridors and recover ammunition.", "Using your best ammunition on every weak enemy." },
    { "Forgiving", "Starting armor and speed give you time to learn melee. Your bow handles threats before they reach sword range.",
      "Katana, wakizashi, yumi and ya, splint mail.",
      "Lead with the katana and shoot tough foes at range.", "Relying on spellcasting in your starting armor." },
    { "Challenging", "Enchanted darts and a camera help you survive from a distance. Your shirt leaves you exposed until you find armor.",
      "+2 darts, camera, credit card, mapping scrolls, extra-healing potions, food, gold, Hawaiian shirt.",
      "Save a camera flash for a dangerous enemy.", "Prolonged melee in your starting gear." },
    { "Forgiving", "A strong shield and solid melee gear give you room for mistakes. Cold resistance helps from the start.",
      "+1 spear (dwarvish for dwarves), dagger, +3 small shield, ration.",
      "Keep your shield equipped and fight from doorways.", "Throwing your main spear without a backup." },
    { "Challenging", "Magic gives you many ways to handle danger. Low early durability and limited casting energy reward careful positioning.",
      "+1 quarterstaff, cloak of magic resistance, force bolt, random spellbook, wand, rings, potions and scrolls, magic marker.",
      "Use force bolt with room to retreat.", "Spending your last casting energy on a fight you can leave." },
};

static const char *const character_races[] = {
    "Any alignment your role allows. Balanced attributes and high potential Strength. Carry a light source for dark areas, since humans lack infravision.",
    "Chaotic. High Intelligence and Wisdom caps, lower Constitution cap, and infravision. Gain sleep resistance at level 4. Pair an elven bow with elven arrows for a multishot bonus.",
    "Lawful. High potential Strength, Dexterity and Constitution, with lower Intelligence and Wisdom caps. Infravision and faster digging.",
    "Neutral. Infravision, above-average Intelligence and lower maximum Strength than humans. Crossbows get a multishot bonus and uncursed touchstones work like blessed ones.",
    "Chaotic. Infravision and starting poison resistance. Lower Intelligence, Wisdom and Charisma caps. Pair an orcish bow with orcish arrows for a multishot bonus.",
};

static const char *const character_genders[] = {
    "He, him, his. Some roles use different titles, such as Caveman and Priest. Valkyries start female. Gender has little effect on early survival. Some eggs carried by a male hero hatch tame.",
    "She, her, hers. Some roles use different titles, such as Cavewoman and Priestess. Valkyries start female. Gender has little effect on early survival. Some female monster forms can lay eggs.",
};

static const char *const character_alignments[] = {
    "Use an altar of your alignment for offerings. Lawful heroes can seek Excalibur with a suitable long sword. Using poisoned weapons can lower your alignment record.",
    "Use an altar of your alignment for offerings. Possible sacrifice gifts include Magicbane, Cleaver and Mjollnir. Some common early enemies give no alignment-record gain when defeated.",
    "Use an altar of your alignment for offerings. Sacrifices can make prayer available sooner. An angry chaotic god can be harder to appease.",
};
