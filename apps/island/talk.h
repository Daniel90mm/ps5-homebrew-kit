// What the people of the island say when no model speaks for them, and what may be traded or given.
// Who they are matches scripts/minds_people.toml, so the model and these lines tell one story.
#pragma once
#include "relay.h"
#include "world.h"

namespace isle {

static const int PARROT_ID = FOLK, SPEAKERS = FOLK + 1;
static const char *const ID[] = {"mira", "otto", "bea", "sten", "pip", "parrot"};
static const char *const NAME[] = {"Mira", "Otto", "Bea", "Sten", "Pip", "Kiko"};
static const char *const TRADE[] = {"fisher", "tinker", "shopkeeper", "old keeper", "harbour police", "your parrot"};

// Three things to talk about each. The right answer makes a friend; the wrong one loses one. A label is a question that
// somebody can ask who has just come to the island; known.h says which ones wait until you have heard of it.
struct Topic { const char *label, *line, *good, *glad, *bad, *cross; };
static const Topic TOPICS[SPEAKERS][3] = {
    {{"What are you mending?", "My nets. The storm tore them badly. I've been sitting here since five this morning, and I'm not even half done.", "Can I hold something for you?", "Yes, please. Take this end and keep it tight. Thanks, that makes it a lot easier.",
      "They look fine to me.", "Then you haven't looked very closely. There's a hole here I could put my head through."},
     {"Was the storm this bad out here too?", "I've fished here for thirty years, and I've never seen one like it. I'm just glad nobody got hurt.", "Were you out in it?", "I was, yes. I only just got the boat in before it got really bad. You're the first one who's asked me about that.",
      "It was only a bit of wind.", "A bit of wind? It broke the lighthouse."},
     {"What's it like to live here?", "Quiet, mostly. I catch fish, I fix my nets, and Bea sells most of what I bring in at her shop.", "Do you like it out on the water?", "I do, actually. It's quiet early in the morning, and I get to think. Thanks for asking.",
      "You must be the best on the island!", "I'm the only one on the island who fishes. You don't have to flatter me."}},
    {{"What's that thing that keeps ticking?", "That's Gudrun, my egg timer. I built her myself. She's supposed to ring when the eggs are done, but she rings whenever she likes.", "How does she work?",
      "Do you really want to know? Nobody ever asks me that! Come here, and I'll show you.", "Why don't you just buy a clock?", "Because I like making things. You don't have to like her, but please don't say it when she can hear you."},
     {"What are all these machines for?", "Sorry about the mess. I've got forty-one machines in here, and I think about twelve of them almost work.", "Which one is your favourite?",
      "The kettle! It says sorry when it boils over. It took me a whole winter to get that right.", "That's a lot of junk.", "It isn't junk. I know it looks like it, but I'm going to use all of it one day."},
     {"Were you here when the storm came?", "I was here the whole time. Well, nearly the whole time. Why do you ask? Did somebody say something?", "No, I just wondered if you were all right.", "Oh. Yes, I'm fine, thank you. I haven't slept much since then, that's all.",
      "You look guilty.", "I'm just tired! I work at night, and this is what I look like in the morning."}},
    {{"What do you sell here?", "Bread, candles and apples, dear, but there isn't much left after the storm. And somebody broke my window, too.", "It's a lovely shop.",
      "Thank you! I clean it every morning before I open, and hardly anybody ever says so.", "Your prices are silly.", "Everything I sell comes by ship, dear, and that costs money. I can't make it any cheaper."},
     {"Who sits in that chair?", "That's where Sten sits. He used to keep the lighthouse. He comes in for coffee every morning, and he owes me for thirty-one of them by now.", "It sounds like you enjoy the company.", "I do. It gets quiet in here, and he's easy to talk to. Please don't tell him I said that.",
      "You should make him pay.", "That's between him and me, dear. I've run this shop for twenty years, and I'm doing fine."},
     {"Would you give me the lamp oil?", "I only have one can left, and no ship is coming with more, so I can't just give it away.", "What would you take for it?",
      "I'd be happy with a fresh fish. Or you could ask Sten to pay for the coffee he owes me.", "Please, please, please?", "I'm sorry, dear, but no. If I gave things away, I'd have to close the shop."}},
    {{"Can I sit here for a bit?", "Of course you can. I'm here most of the day, and I don't get many visitors.", "Then I'm glad I stopped.", "So am I. It's nice to have somebody to talk to. Most people just say hello and walk on.",
      "Actually, I don't have time.", "That's all right. You do what you have to do. I'll be here if you change your mind."},
     {"How did the lighthouse work?", "There's a lamp at the top, and a big lens that makes it bright. A gear turns the lens, so the light goes round. I looked after it for over thirty years.", "Why does it have to turn?",
      "Every lighthouse turns at its own speed, so the sailors can tell which one they're looking at. That's how they knew it was us.", "Isn't it just a big lamp?", "It is a big lamp, but a lot of people got home because of it. I was proud of that."},
     {"Will the weather hold?", "I think it's getting better. But take a coat with you, because it changes quickly out here.", "How can you tell?",
      "Look at the clouds over there. When they're high and thin like that, it usually stays dry. You learn that after a while.", "You're just guessing.", "Maybe I am. But I've been guessing for a long time, and I'm usually right."}},
    {{"What are you guarding?", "The whole harbour! And you're standing in it, and that's not allowed, so you have to pay a fine! The fine is one shell.", "Sorry, officer. What did I do?",
      "Nothing, really. But I still need a shell for the fine. You're nice, though. Most people just laugh at me.", "You're not real police.", "I am! I've got a hat and a notebook! Now it's two shells!"},
     {"Who broke Bea's window?", "A seagull did it. It was really big, and it flew right into the window, and nobody has to ask me about it any more.", "Seagulls are hard to catch.",
      "I know! I ran after it and everything, but it was too fast. You really get it.", "Was it really a seagull?", "Yes! Why does everybody keep asking me that? I already said it was a seagull!"},
     {"How old are you?", "I'm nine, but I'm going to be ten soon, so you can just say ten.", "Ten is old enough to be chief.",
      "Really? Then I'm the chief now! And a chief has to have a deputy, so that has to be you!", "Nine is still little.", "I'm not little! I'm almost as tall as Mira!"}},
    {{"What should we do now, Kiko?", "Be nice to everybody, and ask them about their day. That's what Kiko does. If it doesn't work, bring crackers.", "That's good advice, Kiko.", "Kiko knows! Kiko is very clever. You can say it again if you want to.",
      "Everybody knows that.", "Then why did you ask Kiko? Now Kiko doesn't want to help any more."},
     {"Are you afraid of the dark?", "Kiko doesn't like the dark. He can't see where anything is, and sometimes there are noises.", "We'll get the light back.", "Good. Kiko would like that very much. Can it be soon?",
      "Scaredy bird.", "That's not nice. Can Kiko sit on your shoulder anyway?"},
     {"Do you like the lighthouse?", "Kiko wants to sit at the very top. You can see the whole island from up there.", "I'll take you up there.", "Do you promise? Kiko is going to tell all the gulls!",
      "Parrots belong in cages.", "Kiko has never lived in a cage, and he bites people who say that."}},
};

// First words: to somebody they have never seen, and before and after they have given what they had.
static const char *const FIRST[FOLK] = {
    "Careful, there's glass in the net. Are you the one who came ashore in the storm? I saw what's left of your boat. Are you all right?",
    "Oh, hello! I didn't see you there. Sorry, I don't think we've met. I'm Otto. Don't mind the mess.",
    "Hello! I don't think I've seen you before. Did you come in with the storm? You must be freezing, dear.",
    "Hello there. I don't think I know you. We don't get many new faces out here. I'm Sten.",
    "Stop! Harbour police! I don't know you, and I know everybody here. Who are you, and where did you come from?",
};
static const char *const HELLO[SPEAKERS] = {
    "I found the lens from the lighthouse in my net, and it tore the whole thing open. If you can get me some twine from Otto, we can talk about the lens.",
    "Are you trying to get the lighthouse going again? I've got the gear for it, inside Gudrun, my egg timer. I'd need a brass cog to put in there instead, and the sea took mine out to the little rock.",
    "If you want to light the lamp up there, I do have a can of lamp oil, dear. I'd trade it for a fresh fish. Or you could get Sten to pay for all that coffee.",
    "I used to look after the lighthouse, you know. Sit down with me for a bit, and I'll tell you who has got the parts that are missing.",
    "Harbour police! I see everything that happens here, but it's too much work for one person. Do you want to be my deputy?",
    "Kiko can help! If you press SQUARE, he flies off and gets shiny things for you. He's very good at it.",
};
static const char *const AGAIN[SPEAKERS] = {
    "Hello again. Is the lens still in one piece?", "Oh, hello again! The kettle's working today. Do you want some tea?", "How nice to see you again, dear. Can I get you anything?",
    "There you are. Sit down, if you've got time.", "Did you see anything suspicious? You have to tell me if you did.", "There you are! Kiko was looking for you.",
};
static const char *const DEFAULT_REPLY[SPEAKERS] = {
    "All right. I'll think about that while I finish this.", "Really? That's interesting. I'll have to think about that.", "I see. Thank you for telling me, dear.",
    "Hm. I'd like to think about that one for a bit.", "Okay! I'm writing that down in my notebook!", "Kiko thinks so too.",
};

// A choice that changes something. action: what a model may do in its place ("" for none).
enum Deal {
    LENS_TWINE = 1, LENS_LETTER, LENS_ASK, GEAR_COG, GEAR_SPANNER, GEAR_ASK, OIL_FISH, OIL_TAB, OIL_SECRET, OIL_ASK,
    GET_TWINE, DEPUTY, SHELL_FINE, REPORT_OTTO, REPORT_MIRA, WHO_HAS, PAY_TAB, TAB_SECRET, COME, STAY,
    // The second and third step of each story (Game::allowedStory).
    LETTER_TRUE, LETTER_SOFT, LETTER_SHUT, GEAR_KEPT, GEAR_TOLD, GEAR_BLAMED, STEN_COFFEE, OIL_TRUTH, OIL_TACT, STEN_NIGHT, STEN_KEPT,
    STEN_EASED, STEN_GEAR, PIP_GULL, PIP_KEPT, PIP_TOLD, SORRY, DEALS
};
struct DealText { int who; const char *action, *meaning, *label, *line; int feel = HAPPY; };  // who -1: anyone; feel: the look that goes with the line
static const DealText DEAL[DEALS] = {
    {},
    {MIRA, "trust", "Let the player in on it: they get the lens tomorrow, after one more thing", "Give her the twine",
     "That's just what I needed, thank you. You can have the lens, but there's something I want to ask you first. Can you come by tomorrow, when it's light?"},
    {MIRA, "trust", "Let the player in on it: they get the lens tomorrow, after the letter", "Offer to read her the letter",
     "You'd do that? It's from my brother. I've never told anybody that I can't read it. Could you come back tomorrow, when it's light? And please don't tell anyone.", SURPRISED},
    {MIRA, "trust", "Let the player in on it: they get the lens tomorrow, after one more thing", "Could I borrow the lens?",
     "All right. You've been good company. But I've got a letter that I want somebody to look at with me first. Can you come by in the morning?"},
    {OTTO, "trust", "Let the player in on it: they get the gear tomorrow, and the truth about it", "Give him the brass cog",
     "A cog! That's perfect! I'll take the big gear out of her tonight, so you can have it tomorrow. And then there's something I should tell you about it."},
    {OTTO, "trust", "Let the player in on it: they get the gear tomorrow, and the truth about it", "\"You took it before the storm. It's all right.\"",
     "How did you know? I only wanted to borrow it, and then the storm came, and I didn't dare say anything. Come back tomorrow, and I'll have it ready for you.", AFRAID},
    {OTTO, "trust", "Let the player in on it: they get the gear tomorrow, and the truth about it", "Could I have the gear?",
     "You've been so nice about Gudrun, so yes. It'll take me all night to get it out. Come alone tomorrow, because there's something I haven't told anyone."},
    {BEA, "trust", "Promise the player the oil, if they find out whether Sten would still come in owing nothing", "Trade your fresh fish for the lamp oil",
     "Oh, that's a lovely fish. I'll get the oil ready for you. Could you do me a small favour first? Ask Sten if he'd still come here if he didn't owe me anything."},
    {BEA, "trust", "Promise the player the oil, if they find out whether Sten would still come in owing nothing", "\"Sten has paid his tab.\"",
     "He paid all of it? Then he doesn't have to come in any more. Could you find out if he still wants to, dear? I'll get the oil ready in the meantime."},
    {BEA, "trust", "Promise the player the oil, if they find out whether Sten would still come in owing nothing", "\"Sten pays you every month, doesn't he?\"",
     "How did you work that out? Please don't tell him. But could you ask him if he'd still come in if he didn't owe me anything? Then the oil is yours."},
    {BEA, "trust", "Promise the player the oil, if they find out whether Sten would still come in owing nothing", "Could I have the oil?",
     "I really shouldn't, but I like you. Could you do something for me first? Find out if Sten would still come in if he didn't owe me anything."},
    {OTTO, "give_twine", "Give the player a ball of twine", "Mira needs some twine. Do you have any?",
     "For Mira? Sure, take it. She can pay me later. She always says that, and then she forgets, but I don't mind."},
    {PIP, "", "", "Yes, I'll be your deputy", "Yes! Now I'm allowed to tell you about my cases. The biggest one is that somebody broke Bea's window! And you can ask me about anybody here."},
    {PIP, "", "", "Pay the fine with a shell", "Wow, that's a really nice one! Okay, no more fines, and now you can be my deputy! My biggest case is that somebody broke Bea's window."},
    {PIP, "", "", "Have you seen Otto do anything strange?", "Yes! Otto was up at the lighthouse BEFORE the storm, and he had a spanner with him. When I waved, he hid it behind his back!"},
    {PIP, "", "", "Have you seen Mira do anything strange?", "Mira has a tin box, and she talks to it at night. There's a letter in it. I don't think she can read, so I don't think she knows what it says."},
    {STEN, "", "", "Who has the missing parts?", "Mira has the lens. She's usually down at the east dock. Otto has the gear in his egg timer, over at the west forge. And Bea has the oil in her shop, in the north-east."},
    {STEN, "", "", "Settle your coffee tab with Bea?", "If it helps you get the light going, then I'll pay her today. You can tell her I said so."},
    {STEN, "", "", "How much do you owe Bea by now?", "It's strange. I put money on her counter every month, but she keeps telling me that I owe the same as before."},
    {-1, "come", "Walk along with the player", "Come with me", "Sure, I could use a walk. You go first."},
    {-1, "stay", "Go back to your own day", "Stay here", "All right, I'll go back to what I was doing. See you later."},
    {MIRA, "", "", "Read it out, every word",
     "\"Ida from the sixth house is out on the rocks, calling for her parrot. If you forget everything else, Mira, don't forget her name.\" But there is no sixth house. Here, take the lens.", SAD},
    {MIRA, "", "", "Read her something kinder",
     "\"Keep the lamp on, and don't wait for me with supper.\" Yes, that sounds like him. Is that really all it says? Well, thank you. Here's the lens.", SAD},
    {MIRA, "give_lens", "Hand the player the lens, and leave the letter closed", "Give it back unopened",
     "You're right. I've waited eleven years, so I can wait a bit longer. Here's the lens, but be careful with it, because the edges are sharp.", CALM},
    {OTTO, "give_gear", "Hand over the gear, on the player's promise to keep quiet about it", "\"Nobody will hear it from me.\"",
     "Really? Thank you. I took it the week before the storm, and I've felt awful ever since. Here, it's yours. I'll try to act normal."},
    {OTTO, "own_up", "Hand over the gear, and tell everybody yourself that you loosened it", "\"Tell them yourself. I'll come along.\"",
     "Tell everybody? I don't know if I can. No, you're right, it's better if they hear it from me. Here's the gear. Will you stand next to me when I do it?", AFRAID},
    {OTTO, "", "", "\"Say it was Sten. He slept through it.\"",
     "Sten was asleep? So maybe it wasn't my fault at all? I know I shouldn't be happy about that, but I am. Take the gear, and please don't say I said so.", AFRAID},
    {STEN, "", "", "Would you go to Bea's if you owed nothing?",
     "Of course I would. The coffee isn't even good. I go there because I like talking to her. But don't tell her that."},
    {BEA, "", "", "\"He comes in for you, not the coffee.\"",
     "He said that? Oh. I don't know what to say. Here, take the oil, dear, before I start crying in the middle of the shop.", SURPRISED},
    {BEA, "give_oil", "Hand over the oil, although you still don't know", "\"You'd have to ask him yourself.\"",
     "You're right, I should. I've wanted to ask him for twenty years. Here's your oil, dear, and thank you for being honest with me."},
    {STEN, "admit", "Admit that you were asleep on the night of the storm", "What happened on the night of the storm?",
     "I've told everybody that I saw it happen, but that's not true. I fell asleep. When I woke up the light was out, and somebody was out there in the dark, calling a name.", SAD},
    {STEN, "take_promise", "Accept the player's promise to tell nobody that you slept", "\"I'll keep that to myself.\"",
     "Thank you. I kept that light burning for over thirty years, and I don't want people to remember me for the one night I didn't."},
    {STEN, "be_comforted", "Let the player persuade you that anybody would have slept", "\"Anybody would have fallen asleep.\"",
     "Do you think so? I haven't been able to look at those stairs since it happened. Maybe I'll go up there again when you get it working."},
    {STEN, "", "", "\"The gear was loose. It wasn't you.\"",
     "It was loose? So the light would have stopped even if I'd been awake? All this time I thought it was my fault. And I think I know who did it, too.", SURPRISED},
    {PIP, "admit", "Admit that you broke Bea's window, and that there was no gull", "What did the seagull look like?",
     "It was white, and it had... okay, there wasn't any seagull. It was me. I had a slingshot, and I wanted to see how far it could shoot. Please don't tell Bea!", AFRAID},
    {PIP, "take_promise", "Accept the player's promise to tell nobody about the window", "\"Case closed. I won't tell anyone.\"",
     "Really? Do you promise? Thank you! And I won't make things up any more. From now on I'll only say what really happened."},
    {PIP, "own_up", "Go and tell Bea yourself that you broke the window", "\"Tell her yourself. I'll wait here.\"",
     "Do I have to? She's going to be so angry. But okay, I'll do it. Can you wait here, so I know you're close?", AFRAID},
    {-1, "forgive", "Forgive the player for telling what they had promised to keep", "Say you're sorry you told",
     "You promised you wouldn't tell anyone, and then I heard it from somebody else. That really hurt. Give me a day, and then we can talk.", SAD},
};


// First words when a story is under way: the day it has to wait, and the day after.
static const char *const NOT_YET[FOLK] = {
    "Come back tomorrow morning. I want to read it in daylight.", "I'm still working on it! She's in pieces all over the table. Can you come back tomorrow?",
    "Have you talked to him yet, dear? There's no hurry. I'm just curious.", "I've told you more than I meant to. Please keep it to yourself.",
    "You didn't tell Bea, did you? Please don't tell her."};
static const char *const READY[FOLK] = {
    "Here's the letter. I haven't opened it. Will you sit down with me?", "I got it out! It's right here. But I have to tell you something first. I took it from the lighthouse before the storm, so it's my fault that the light went out.",
    "You've talked to him, haven't you? What did he say?", "Hello again. If you want to talk about that night, I think I'm ready.",
    "I couldn't sleep, because I kept thinking about Bea's window. Don't look at me like that!"};
static const char *const BETRAYED[FOLK] = {
    "That letter was private. Now everybody's talking about it, and they heard it from you.", "You said you wouldn't tell anyone, and I believed you. Now nobody wants to come to my shed.",
    "I told you that because I trusted you, dear. Now my customers are talking about it.", "So now they all know I fell asleep. I wish you'd let me tell them myself.",
    "You TOLD! You promised, and then you told! You're not my deputy any more!"};
static const char *const LANTERN[FOLK] = {  // after midnight, because everybody says they would
    "I don't know how I got out here. I was in bed. Can you stay with me? I don't want to be alone out here.",
    "Everybody said I'd be out here, and now I am, and I don't know why! Can you hold the lantern? My hands are shaking.",
    "I'm not afraid, dear. At least that's what everybody keeps telling me. But would you mind staying close?",
    "I haven't been outside at this hour for years. Keep looking at it. It doesn't come closer while you're looking.",
    "I'm being brave. Everybody says I'm brave. Can you hold my hand? But don't tell anyone."};
static const char *const UNSEEN[FOLK] = {  // when the island believes that you drowned
    "That's funny. I thought somebody was standing there.", "Gudrun, did you hear that? No? It got really cold in here all of a sudden.",
    "It's cold in here again. I really have to get that door fixed.", "Poor thing. We'd only just met, and I was starting to like having company.",
    "Hello? Is somebody there? I can hear you breathing!"};

}  // namespace isle
