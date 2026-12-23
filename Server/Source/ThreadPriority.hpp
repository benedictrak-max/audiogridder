/*
 * Licensed under MIT (https://github.com/apohl79/audiogridder/blob/master/COPYING)
 */

#ifndef ThreadPriority_hpp
#define ThreadPriority_hpp

namespace e47 {

// Lower the priority of the calling thread, does nothing on systems where this is not needed
void lowerCurrentThreadPriority();

}  // namespace e47

#endif /* ThreadPriority_hpp */
